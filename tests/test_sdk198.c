#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <stdint.h>
#include <limits.h>
#include <inttypes.h>
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
int sdk198_edges(void){
 int n=0,k=-1,consumed=-1;unsigned u=0;char text[8],c=0;long long ll=0;
 CHECK(sscanf("  -42, 0x2a abc!","%d, %i %3s%c%n",&n,&k,text,&c,&consumed)==4);
 CHECK(n==-42&&k==42&&!strcmp(text,"abc")&&c=='!'&&consumed==16);
 CHECK(sscanf("077 0xFF -9223372036854775808","%i %x %lld",&k,&u,&ll)==3&&k==63&&u==255&&ll==LLONG_MIN);
 CHECK(sscanf("a 12","%*c %d",&n)==1&&n==12);
 CHECK(sscanf("abc","%d",&n)==0);CHECK(sscanf("","%d",&n)==EOF);
 CHECK(sscanf("12345","%2d%3d",&n,&k)==2&&n==12&&k==345);
 CHECK(sscanf("0xZ","%x",&u)==0);CHECK(sscanf("0x1","%1i%c",&k,&c)==2&&k==0&&c=='x');
 CHECK(sscanf("2147483648","%d",&n)==0&&errno==ERANGE);
 CHECK(sscanf("123.5","%f",(float*)0)==0&&errno==EINVAL);
 FILE *f=fopen("/projects/scan-test.txt","w+");CHECK(f);
 CHECK(fputs("12x 34",f)==0);rewind(f);
 CHECK(fscanf(f,"%d",&n)==1&&n==12&&ftell(f)==2);
 fpos_t pos;CHECK(fgetpos(f,&pos)==0&&pos==2);CHECK(fgetc(f)=='x');CHECK(ungetc('Y',f)=='Y'&&ftell(f)==2);
 CHECK(fgetc(f)=='Y');CHECK(fsetpos(f,&pos)==0&&fgetc(f)=='x');
 CHECK(fscanf(f,"%d",&n)==1&&n==34);CHECK(fgetc(f)==EOF&&feof(f));CHECK(ungetc('z',f)=='z'&&!feof(f));CHECK(fgetc(f)=='z');CHECK(fgetc(f)==EOF);CHECK(fclose(f)==0);
 char buf[80];CHECK(snprintf(buf,sizeof buf,"%+06d %#06x %-5.3s %.0d %#.0o",-12,42u,"abcd",0,0u)==22);
 CHECK(!strcmp(buf,"-00012 0x002a abc    0"));
 CHECK(snprintf(buf,sizeof buf,"%*.*d",-6,4,12)==6&&!strcmp(buf,"0012  "));
 CHECK(snprintf(buf,sizeof buf,"%hhd %hhu %jd",(int)-3,(int)250,(intmax_t)LLONG_MIN)>0&&!strcmp(buf,"-3 250 -9223372036854775808"));
 CHECK(snprintf(buf,sizeof buf,"abc%n",&n)==3&&n==3);
 CHECK(sprintf(buf,"%#x",42u)==4&&!strcmp(buf,"0x2a"));
 CHECK(atoll("-12")==-12&&strtoull("18446744073709551615",NULL,10)==ULLONG_MAX);
 div_t d=div(-11,3);CHECK(d.quot==-3&&d.rem==-2);CHECK(llabs(-42)==42);
 int_fast16_t fast=0;int64_t wide=0;
 CHECK(sscanf("-7 9223372036854775807","%" SCNdFAST16 " %" SCNd64,&fast,&wide)==2&&fast==-7&&wide==INT64_MAX);
 CHECK(snprintf(buf,sizeof buf,"%" PRIdFAST16 " %" PRId64,fast,wide)>0&&!strcmp(buf,"-7 9223372036854775807"));
 wchar_t *wend;CHECK(wcstoimax(L" -0x2a!",&wend,0)==-42&&*wend==L'!');
 CHECK(wcstoumax(L"18446744073709551615",NULL,10)==UINTMAX_MAX);
 CHECK(imaxabs(-7)==7&&imaxdiv(9,2).rem==1);
 return 0;
}
