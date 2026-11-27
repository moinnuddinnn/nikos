#include <stdio.h>
#include <string.h>
#include <errno.h>
#include "sdk_abi.h"
extern void sdk_files_setup(void);
extern void sdk_test_input(const char *path);
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
int sdk_stdin_edges(void){
 FILE *f=fopen("/projects/in.txt","w");CHECK(f);CHECK(fputs("12 30 hello\n",f)==0);CHECK(!fclose(f));
 sdk_test_input("/projects/in.txt");
 int a,b;char s[16];CHECK(scanf("%d %d %15s",&a,&b,s)==3&&a==12&&b==30&&!strcmp(s,"hello"));
 CHECK(getchar()=='\n');CHECK(getchar()==EOF&&feof(stdin));CHECK(ungetc('X',stdin)=='X'&&!feof(stdin));CHECK(getchar()=='X');CHECK(getchar()==EOF);
 f=fopen("/projects/big.txt","wb");CHECK(f);unsigned char data[700],out[700];for(unsigned i=0;i<700;i++)data[i]=(unsigned char)i;
 CHECK(fwrite(data,1,sizeof data,f)==sizeof data);CHECK(!fclose(f));sdk_test_input("/projects/big.txt");clearerr(stdin);
 CHECK(fread(out,7,100,stdin)==100&&!memcmp(data,out,sizeof data));CHECK(getchar()==EOF&&feof(stdin));
 sdk_test_input("/projects/in.txt");clearerr(stdin);CHECK(fgets(s,sizeof s,stdin)&&!strcmp(s,"12 30 hello\n"));
 CHECK(remove("/projects/in.txt")==-1&&errno==EBUSY);
 CHECK(rename("/projects/big.txt","/projects/in.txt")==-1&&errno==EEXIST);
 CHECK(!rename("/projects/big.txt","/projects/moved.txt"));
 f=fopen("/projects/moved.txt","r");CHECK(f);CHECK(fgetc(f)==0);CHECK(!fclose(f));
 CHECK(!remove("/projects/moved.txt"));CHECK(!fopen("/projects/moved.txt","r")&&errno==ENOENT);
 return 0;
}
