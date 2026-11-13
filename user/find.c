#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"
#include "kernel/fs.h"
#include "kernel/param.h"

// Part B

int has_exec = 0;
int exec_argc = 0;
char *exec_argv[MAXARG];

void run_exec(char *filepath) {
  char *args[MAXARG];
  int i;
  for(i = 0; i < exec_argc; i++){
    args[i] = exec_argv[i];
  }
  args[exec_argc] = filepath;
  args[exec_argc + 1] = 0;

  int pid = fork();
  if(pid < 0){
    fprintf(2, "find: fork failed\n");
    exit(1);
  }
  if(pid == 0){
    exec(args[0], args);
    fprintf(2, "find: exec %s failed\n", args[0]);
    exit(1);
  } else {
    wait(0);
  }
}

// Part A

// Hàm phụ trợ để so khớp tên file cuối đường dẫn
char* fmtname(char *path) {
  char *p;
  // Tìm ký tự '/' cuối cùng trong đường dẫn
  for(p = path + strlen(path); p >= path && *p != '/'; p--)
    ;
  p++;
  return p;
}

void find(char *path, char *target) {
  char buf[512], *p;
  int fd;
  struct dirent de;
  struct stat st;

  // 1. Mở thư mục hoặc file tại đường dẫn path
  if((fd = open(path, 0)) < 0){
    fprintf(2, "find: cannot open %s\n", path);
    return;
  }

  // 2. Lấy thông tin (stat) của descriptor để biết là file hay thư mục
  if(fstat(fd, &st) < 0){
    fprintf(2, "find: cannot stat %s\n", path);
    close(fd);
    return;
  }

  switch(st.type){
  case T_FILE:
    // Nếu là file, kiểm tra xem tên có khớp với target không
    if(strcmp(fmtname(path), target) == 0){
      if(has_exec){
        run_exec(path); // <--- PART B: Chạy lệnh nếu có -exec
      } else {
        printf("%s\n", path); // <--- PART A: In ra màn hình như cũ
      }
    }
    break;

  case T_DIR:
    // Kiểm tra độ dài đường dẫn xem có bị tràn bộ đệm buf không
    if(strlen(path) + 1 + DIRSIZ + 1 > sizeof(buf)){
      printf("find: path too long\n");
      break;
    }
    strcpy(buf, path);
    p = buf + strlen(buf);
    *p++ = '/';

    // Đọc từng entry bên trong thư mục
    while(read(fd, &de, sizeof(de)) == sizeof(de)){
      if(de.inum == 0)
        continue;
      
      // Bỏ qua thư mục hiện tại (.) và thư mục cha (..)
      if(strcmp(de.name, ".") == 0 || strcmp(de.name, "..") == 0)
        continue;

      // Tạo đường dẫn mới đến file/thư mục con: path/de.name
      memmove(p, de.name, DIRSIZ);
      p[DIRSIZ] = 0;

      // Gọi đệ quy cho file/thư mục con này (Giữ nguyên cú pháp Part A)
      find(buf, target);
    }
    
    // Kiểm tra nếu chính tên thư mục hiện tại khớp với target thì in ra
    if(strcmp(fmtname(path), target) == 0){
      if(has_exec){
        run_exec(path); // <--- PART B
      } else {
        printf("%s\n", path); // <--- PART A
      }
    }
    break;
  }
  close(fd);
}

// HÀM MAIN

int main(int argc, char *argv[]) {
  if(argc < 3){
    // Nếu thiếu tham số, báo lỗi cách dùng
    fprintf(2, "Usage: find <path> <name> [-exec cmd ...]\n");
    exit(1);
  }

  // Quét tham số -exec từ dòng lệnh (Part B)
  for(int i = 3; i < argc; i++){
    if(strcmp(argv[i], "-exec") == 0){
      has_exec = 1;
      for(int j = i + 1; j < argc; j++){
        exec_argv[exec_argc++] = argv[j];
      }
      break;
    }
  }

  find(argv[1], argv[2]);
  exit(0);
}
