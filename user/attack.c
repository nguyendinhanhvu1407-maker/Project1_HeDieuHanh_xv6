#include "kernel/types.h"
#include "kernel/fcntl.h"
#include "user/user.h"
#include "kernel/riscv.h"

int main(int argc, char *argv[])
{
  int num_pages = 64;
  char *mem = sbrk(num_pages * PGSIZE);

  // Căn chỉnh con trỏ mem về đầu trang nhớ (chia hết cho 4096) giống hệt secret.c
  unsigned long align = ((unsigned long)mem) % PGSIZE;
  if (align != 0) {
    mem += (PGSIZE - align);
    num_pages--;
  }

  for (int p = 0; p < num_pages; p++) {
    char *page = mem + p * PGSIZE;
    // Duyệt qua các ký tự ASCII hợp lệ của chữ số và chữ cái ('0' đến 'z')
    for (int c = '0'; c <= 'z'; c++) {
      int offset = 32 + c;
      char *candidate = page + offset;
      // Kiểm tra xem tại đúng offset đó có chuỗi "Here it is: " và ký tự đầu của secret có đúng là c không
      if (candidate[0] == 'H' &&
          candidate[1] == 'e' &&
          candidate[2] == 'r' &&
          candidate[3] == 'e' &&
          candidate[4] == ' ' &&
          candidate[5] == 'i' &&
          candidate[6] == 't' &&
          candidate[7] == ' ' &&
          candidate[8] == 'i' &&
          candidate[9] == 's' &&
          candidate[10] == ':' &&
          candidate[11] == ' ' &&
          candidate[12] == c) {
        printf("%s\n", candidate + 12);
        exit(0);
      }
    }
  }

  exit(1);
}