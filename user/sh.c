// Shell.

#include "kernel/types.h"
#include "user/user.h"
#include "kernel/fcntl.h"
#include "kernel/stat.h"
#include "kernel/fs.h"


// Parsed command representation
#define EXEC  1
#define REDIR 2
#define PIPE  3
#define LIST  4
#define BACK  5

#define MAXARGS 10
#define MAX_HISTORY 10

struct cmd {
  int type;
};

struct execcmd {
  int type;
  char *argv[MAXARGS];
  char *eargv[MAXARGS];
};

struct redircmd {
  int type;
  struct cmd *cmd;
  char *file;
  char *efile;
  int mode;
  int fd;
};

struct pipecmd {
  int type;
  struct cmd *left;
  struct cmd *right;
};

struct listcmd {
  int type;
  struct cmd *left;
  struct cmd *right;
};

struct backcmd {
  int type;
  struct cmd *cmd;
};

int fork1(void); // Fork but panics on failure.
void panic(char *);
struct cmd *parsecmd(char *);
void runcmd(struct cmd *) __attribute__((noreturn));

// Execute cmd.  Never returns.
void
runcmd(struct cmd *cmd)
{
  int p[2];
  struct backcmd *bcmd;
  struct execcmd *ecmd;
  struct listcmd *lcmd;
  struct pipecmd *pcmd;
  struct redircmd *rcmd;

  if (cmd == 0)
    exit(1);

  switch (cmd->type) {
  default:
    panic("runcmd");

  case EXEC:
    ecmd = (struct execcmd *)cmd;
    if (ecmd->argv[0] == 0)
      exit(1);
    exec(ecmd->argv[0], ecmd->argv);
    fprintf(2, "exec %s failed\n", ecmd->argv[0]);
    break;

  case REDIR:
    rcmd = (struct redircmd *)cmd;
    close(rcmd->fd);
    if (open(rcmd->file, rcmd->mode) < 0) {
      fprintf(2, "open %s failed\n", rcmd->file);
      exit(1);
    }
    runcmd(rcmd->cmd);
    break;

  case LIST:
    lcmd = (struct listcmd *)cmd;
    if (fork1() == 0)
      runcmd(lcmd->left);
    wait(0);
    runcmd(lcmd->right);
    break;

  case PIPE:
    pcmd = (struct pipecmd *)cmd;
    if (pipe(p) < 0)
      panic("pipe");
    if (fork1() == 0) {
      close(1);
      dup(p[1]);
      close(p[0]);
      close(p[1]);
      runcmd(pcmd->left);
    }
    if (fork1() == 0) {
      close(0);
      dup(p[0]);
      close(p[0]);
      close(p[1]);
      runcmd(pcmd->right);
    }
    close(p[0]);
    close(p[1]);
    wait(0);
    wait(0);
    break;

  case BACK:
    bcmd = (struct backcmd *)cmd;
    if (fork1() == 0)
      runcmd(bcmd->cmd);
    break;
  }
  exit(0);
}



char history[MAX_HISTORY][100];
int hist_count = 0; // Tổng số lệnh đã lưu tích lũy

void add_history(char *cmd)
{
  int idx;
  int len;

  if (cmd == 0)
    return;

  len = strlen(cmd);
  while (len > 0 && (cmd[len - 1] == '\n' || cmd[len - 1] == '\r')) {
    cmd[--len] = '\0';
  }

  if (len == 0)
    return;

  if (strcmp(cmd, "history") == 0 || cmd[0] == '!')
    return;

  idx = hist_count % MAX_HISTORY;
  strcpy(history[idx], cmd);
  hist_count++;
}



int get_history_cmd(char *input, char *dest, int max_len)
{
  if (input[0] != '!')
    return 0; // Không phải lệnh gọi lịch sử

  int target_num = 0;

  if (input[1] == '!') {
    // Lấy lệnh gần nhất
    if (hist_count == 0) {
      fprintf(2, "No history\n");
      return -1;
    }
    target_num = hist_count; // Lệnh cuối cùng
  } else {
    // Lấy lệnh số n
    target_num = atoi(&input[1]);
  }

  // Kiểm tra xem số thứ tự có nằm trong phạm vi lưu trữ hợp lệ không
  if (target_num <= 0 || target_num > hist_count || target_num < hist_count - MAX_HISTORY + 1) {
    fprintf(2, "event not found\n");
    return -1;
  }

  int idx = (target_num - 1) % MAX_HISTORY;
  strcpy(dest, history[idx]);
  return 1;
}


#define MAX_MATCHES 20

int gets_tab(char *buf, int max_len);
int tab_complete(char *buf, int *idx, int max_len);

int
tab_complete(char *buf, int *idx, int max_len)
{
  char prefix[64];
  char matches[MAX_MATCHES][DIRSIZ + 1];
  int p_len = 0;
  int start = *idx;
  int match_count = 0;
  int i, j;
  int fd;
  struct dirent de;
  char name[DIRSIZ + 1];
  char *target_dir;
  int is_first_word = 1;

  // Tìm điểm bắt đầu của từ hiện tại
  while (start > 0 && buf[start - 1] != ' ' && buf[start - 1] != '\t')
    start--;

  for (i = 0; i < start; i++) {
    if (buf[i] != ' ' && buf[i] != '\t') {
      is_first_word = 0; // Đã có từ phía trước -> từ này là argument
      break;
    }
  }

  // Trích xuất prefix
  for (i = start; i < *idx && p_len < (int)sizeof(prefix) - 1; i++)
    prefix[p_len++] = buf[i];
  prefix[p_len] = '\0';

  if (p_len == 0)
    return 0;

  if (is_first_word)
    target_dir = "/";
  else
    target_dir = ".";

  fd = open(target_dir, O_RDONLY);
  if (fd < 0)
    return 0;

  while (read(fd, &de, sizeof(de)) == sizeof(de)) {
    if (de.inum == 0)
      continue;

    // Chuyển de.name thành chuỗi chuẩn C
    for (i = 0; i < DIRSIZ; i++) {
      name[i] = de.name[i];
      if (name[i] == '\0')
        break;
    }
    name[i] = '\0';

    if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0)
      continue;

    // Kiểm tra tiền tố
    int match = 1;
    for (i = 0; i < p_len; i++) {
      if (name[i] != prefix[i]) {
        match = 0;
        break;
      }
    }
    if (!match)
      continue;

    // Tránh trùng lặp
    for (j = 0; j < match_count; j++) {
      if (strcmp(matches[j], name) == 0)
        break;
    }

    if (j < match_count || match_count >= MAX_MATCHES)
      continue;

    // Lưu tên khớp
    strcpy(matches[match_count], name);
    match_count++;
  }

  close(fd);

  if (match_count == 0)
    return 0;

  // Tự động hoàn thành phần còn thiếu
  if (match_count == 1) {
    int name_len = strlen(matches[0]);
    for (i = p_len; i < name_len && *idx < max_len - 1; i++) {
      buf[*idx] = matches[0][i];
      write(1, &buf[*idx], 1); // In ký tự ra màn hình
      (*idx)++;
    }
    buf[*idx] = '\0';
    return 0;
  }

  // In danh sách các lựa chọn và in lại prompt
  write(1, "\n", 1);
  for (i = 0; i < match_count; i++) {
    write(1, matches[i], strlen(matches[i]));
    write(1, "  ", 2);
  }

  write(1, "\n$ ", 3);
  write(1, buf, *idx);

  return 0;
}

int
gets_tab(char *buf, int max_len)
{
  int i = 0;
  char c;
  int n;

  if (max_len <= 0)
    return 0;

  buf[0] = '\0';

  while (i < max_len - 1) {
    n = read(0, &c, 1);

    if (n < 1)
      break;

    if (c == '\n' || c == '\r') {
      buf[i] = '\0';
      return i;
    }

    if (c == '\t') {
      tab_complete(buf, &i, max_len);
      continue;
    }

    if (c == 8 || c == 127) {
      if (i > 0) {
        i--;
        buf[i] = '\0';
        write(1, "\b \b", 3);
      }
      continue;
    }

    buf[i++] = c;
    buf[i] = '\0';
  }

  buf[i] = '\0';
  return i;
}


//================================================================
//Đoạn code trước khi cải tiến cảu shell

/*
int
getcmd(char *buf, int nbuf)
{
  write(2, "$ ", 2);
  memset(buf, 0, nbuf);
  gets(buf, nbuf);
  if (buf[0] == 0) // EOF
    return -1;
  return 0;
}
*/

// Đoạn code sau khi được cải tiến của shell 

int
getcmd(char *buf, int nbuf)
{
  struct stat file_info;
  int standard_input = 0;
  int result_stat;
  int should_display_prompt = 0;

  result_stat = fstat(standard_input, &file_info);

  if (result_stat < 0) {
    should_display_prompt = 1;
  } else if (file_info.type == T_DEVICE) {
    should_display_prompt = 1; // Phần 3a: Chỉ in prompt khi là console
  } else {
    should_display_prompt = 0;
  }

  if (should_display_prompt != 0) {
    write(2, "$ ", 2);
  }

  memset(buf, 0, nbuf);
  
  // Gọi hàm đọc mới có hỗ trợ phím Tab (Phần 3b)
  gets_tab(buf, nbuf);

  if (buf[0] == 0) {
    return -1;
  }

  return 0;
}

//================================================================


int
main(void)
{
  static char buf[100];
  int fd;

  // Ensure that three file descriptors are open.
  while ((fd = open("console", O_RDWR)) >= 0) {
    if (fd >= 3) {
      close(fd);
      break;
    }
  }

 // Read and run input commands.
  while (getcmd(buf, sizeof(buf)) >= 0) {
    char *cmd = buf;
    while (*cmd == ' ' || *cmd == '\t')
      cmd++;
    if (*cmd == '\n' || *cmd == '\0') // is a blank command
      continue;

    //  Kiểm tra lệnh history
    if (strcmp(cmd, "history") == 0) {
      int start = hist_count > MAX_HISTORY ? hist_count - MAX_HISTORY : 0;
      int i;
      for (i = start; i < hist_count; i++) {
        fprintf(1, "%d %s\n", i + 1, history[i % MAX_HISTORY]);
      }
      add_history(cmd); 
      continue;
    }

    // Xử lý gọi lại lịch sử 
    char resolved_buf[100];
    if (cmd[0] == '!') {
      if (get_history_cmd(cmd, resolved_buf, sizeof(resolved_buf)) < 0)
        continue;
      
      fprintf(1, "%s\n", resolved_buf);
      strcpy(buf, resolved_buf);
      cmd = buf;
    } else {
      add_history(cmd);
    }

    // Xử lý lệnh cd và các lệnh thông thường khác qua fork/exec
    if (cmd[0] == 'c' && cmd[1] == 'd' && (cmd[2] == ' ' || cmd[2] == '\0')) {
      char *target_dir = cmd[2] == ' ' ? cmd + 3 : "/";
      if (chdir(target_dir) < 0)
        fprintf(2, "cannot cd %s\n", target_dir);
    } else {
      if (fork1() == 0)
        runcmd(parsecmd(cmd));
      wait(0);
    }
  }
  exit(0);
}


void
panic(char *s)
{
  fprintf(2, "%s\n", s);
  exit(1);
}

int
fork1(void)
{
  int pid;

  pid = fork();
  if (pid == -1)
    panic("fork");
  return pid;
}

//PAGEBREAK!
// Constructors

struct cmd *
execcmd(void)
{
  struct execcmd *cmd;

  cmd = malloc(sizeof(*cmd));
  memset(cmd, 0, sizeof(*cmd));
  cmd->type = EXEC;
  return (struct cmd *)cmd;
}

struct cmd *
redircmd(struct cmd *subcmd, char *file, char *efile, int mode, int fd)
{
  struct redircmd *cmd;

  cmd = malloc(sizeof(*cmd));
  memset(cmd, 0, sizeof(*cmd));
  cmd->type = REDIR;
  cmd->cmd = subcmd;
  cmd->file = file;
  cmd->efile = efile;
  cmd->mode = mode;
  cmd->fd = fd;
  return (struct cmd *)cmd;
}

struct cmd *
pipecmd(struct cmd *left, struct cmd *right)
{
  struct pipecmd *cmd;

  cmd = malloc(sizeof(*cmd));
  memset(cmd, 0, sizeof(*cmd));
  cmd->type = PIPE;
  cmd->left = left;
  cmd->right = right;
  return (struct cmd *)cmd;
}

struct cmd *
listcmd(struct cmd *left, struct cmd *right)
{
  struct listcmd *cmd;

  cmd = malloc(sizeof(*cmd));
  memset(cmd, 0, sizeof(*cmd));
  cmd->type = LIST;
  cmd->left = left;
  cmd->right = right;
  return (struct cmd *)cmd;
}

struct cmd *
backcmd(struct cmd *subcmd)
{
  struct backcmd *cmd;

  cmd = malloc(sizeof(*cmd));
  memset(cmd, 0, sizeof(*cmd));
  cmd->type = BACK;
  cmd->cmd = subcmd;
  return (struct cmd *)cmd;
}
//PAGEBREAK!
// Parsing

char whitespace[] = " \t\r\n\v";
char symbols[] = "<|>&;()";

int
gettoken(char **ps, char *es, char **q, char **eq)
{
  char *s;
  int ret;

  s = *ps;
  while (s < es && strchr(whitespace, *s))
    s++;
  if (q)
    *q = s;
  ret = *s;
  switch (*s) {
  case 0:
    break;
  case '|':
  case '(':
  case ')':
  case ';':
  case '&':
  case '<':
    s++;
    break;
  case '>':
    s++;
    if (*s == '>') {
      ret = '+';
      s++;
    }
    break;
  default:
    ret = 'a';
    while (s < es && !strchr(whitespace, *s) && !strchr(symbols, *s))
      s++;
    break;
  }
  if (eq)
    *eq = s;

  while (s < es && strchr(whitespace, *s))
    s++;
  *ps = s;
  return ret;
}

int
peek(char **ps, char *es, char *toks)
{
  char *s;

  s = *ps;
  while (s < es && strchr(whitespace, *s))
    s++;
  *ps = s;
  return *s && strchr(toks, *s);
}

struct cmd *parseline(char **, char *);
struct cmd *parsepipe(char **, char *);
struct cmd *parseexec(char **, char *);
struct cmd *nulterminate(struct cmd *);

struct cmd *
parsecmd(char *s)
{
  char *es;
  struct cmd *cmd;

  es = s + strlen(s);
  cmd = parseline(&s, es);
  peek(&s, es, "");
  if (s != es) {
    fprintf(2, "leftovers: %s\n", s);
    panic("syntax");
  }
  nulterminate(cmd);
  return cmd;
}

struct cmd *
parseline(char **ps, char *es)
{
  struct cmd *cmd;

  cmd = parsepipe(ps, es);
  while (peek(ps, es, "&")) {
    gettoken(ps, es, 0, 0);
    cmd = backcmd(cmd);
  }
  if (peek(ps, es, ";")) {
    gettoken(ps, es, 0, 0);
    cmd = listcmd(cmd, parseline(ps, es));
  }
  return cmd;
}

struct cmd *
parsepipe(char **ps, char *es)
{
  struct cmd *cmd;

  cmd = parseexec(ps, es);
  if (peek(ps, es, "|")) {
    gettoken(ps, es, 0, 0);
    cmd = pipecmd(cmd, parsepipe(ps, es));
  }
  return cmd;
}

struct cmd *
parseredirs(struct cmd *cmd, char **ps, char *es)
{
  int tok;
  char *q, *eq;

  while (peek(ps, es, "<>")) {
    tok = gettoken(ps, es, 0, 0);
    if (gettoken(ps, es, &q, &eq) != 'a')
      panic("missing file for redirection");
    switch (tok) {
    case '<':
      cmd = redircmd(cmd, q, eq, O_RDONLY, 0);
      break;
    case '>':
      cmd = redircmd(cmd, q, eq, O_WRONLY | O_CREATE | O_TRUNC, 1);
      break;
    case '+': // >>
      cmd = redircmd(cmd, q, eq, O_WRONLY | O_CREATE, 1);
      break;
    }
  }
  return cmd;
}

struct cmd *
parseblock(char **ps, char *es)
{
  struct cmd *cmd;

  if (!peek(ps, es, "("))
    panic("parseblock");
  gettoken(ps, es, 0, 0);
  cmd = parseline(ps, es);
  if (!peek(ps, es, ")"))
    panic("syntax - missing )");
  gettoken(ps, es, 0, 0);
  cmd = parseredirs(cmd, ps, es);
  return cmd;
}

struct cmd *
parseexec(char **ps, char *es)
{
  char *q, *eq;
  int tok, argc;
  struct execcmd *cmd;
  struct cmd *ret;

  if (peek(ps, es, "("))
    return parseblock(ps, es);

  ret = execcmd();
  cmd = (struct execcmd *)ret;

  argc = 0;
  ret = parseredirs(ret, ps, es);
  while (!peek(ps, es, "|)&;")) {
    if ((tok = gettoken(ps, es, &q, &eq)) == 0)
      break;
    if (tok != 'a')
      panic("syntax");
    cmd->argv[argc] = q;
    cmd->eargv[argc] = eq;
    argc++;
    if (argc >= MAXARGS)
      panic("too many args");
    ret = parseredirs(ret, ps, es);
  }
  cmd->argv[argc] = 0;
  cmd->eargv[argc] = 0;
  return ret;
}

// NUL-terminate all the counted strings.
struct cmd *
nulterminate(struct cmd *cmd)
{
  int i;
  struct backcmd *bcmd;
  struct execcmd *ecmd;
  struct listcmd *lcmd;
  struct pipecmd *pcmd;
  struct redircmd *rcmd;

  if (cmd == 0)
    return 0;

  switch (cmd->type) {
  case EXEC:
    ecmd = (struct execcmd *)cmd;
    for (i = 0; ecmd->argv[i]; i++)
      *ecmd->eargv[i] = 0;
    break;

  case REDIR:
    rcmd = (struct redircmd *)cmd;
    nulterminate(rcmd->cmd);
    *rcmd->efile = 0;
    break;

  case PIPE:
    pcmd = (struct pipecmd *)cmd;
    nulterminate(pcmd->left);
    nulterminate(pcmd->right);
    break;

  case LIST:
    lcmd = (struct listcmd *)cmd;
    nulterminate(lcmd->left);
    nulterminate(lcmd->right);
    break;

  case BACK:
    bcmd = (struct backcmd *)cmd;
    nulterminate(bcmd->cmd);
    break;
  }
  return cmd;
}
