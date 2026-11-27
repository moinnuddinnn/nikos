#include <time.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "sdk_abi.h"
extern int64_t mos_sdk_wall_time(void);
time_t time(time_t *out){time_t t=(time_t)mos_sdk_wall_time();if(out)*out=t;return t;}
/* No process CPU accounting yet. Do not report elapsed wall time as CPU time. */
clock_t clock(void){return (clock_t)-1;}
int timespec_get(struct timespec *ts,int base){if(base!=TIME_UTC)return 0;time_t t=time(NULL);if(t==(time_t)-1)return 0;ts->tv_sec=t;ts->tv_nsec=0;return TIME_UTC;}
#ifdef MOS_SDK_FLOAT
double difftime(time_t a,time_t b){return (double)a-(double)b;}
#endif
static int leap(int y){return y%4==0&&(y%100!=0||y%400==0);}
static int mdays(int y,int m){static const unsigned char n[]={31,28,31,30,31,30,31,31,30,31,30,31};return n[m]+(m==1&&leap(y));}
static int64_t divfloor(int64_t a,int64_t b){int64_t q=a/b;return q-(a%b<0);}
static int64_t year_days(int y){int64_t d=0;if(y>=1970){for(int k=1970;k<y;k++)d+=365+leap(k);}else for(int k=y;k<1970;k++)d-=365+leap(k);return d;}
static struct tm result;
struct tm *gmtime(const time_t *t){
 if(*t < -2208988800L || *t > 253402300799L)return NULL;
 int64_t days=divfloor(*t,86400), rem=*t-days*86400, d=days;int y=1970,m=0;
 while(d<0){--y;d+=365+leap(y);}while(d>=365+leap(y)){d-=365+leap(y);++y;}
 int yd=(int)d;while(d>=mdays(y,m)){d-=mdays(y,m);++m;}
 int w=(int)((days+4)%7);if(w<0)w+=7;
 result=(struct tm){.tm_sec=(int)(rem%60),.tm_min=(int)(rem/60%60),.tm_hour=(int)(rem/3600),.tm_mday=(int)d+1,.tm_mon=m,.tm_year=y-1900,.tm_wday=w,.tm_yday=yd,.tm_isdst=0};return &result;
}
struct tm *localtime(const time_t *t){return gmtime(t);}
time_t mktime(struct tm *t){
 int64_t y=(int64_t)t->tm_year+1900+divfloor(t->tm_mon,12);int m=t->tm_mon%12;if(m<0)m+=12;
 if(y<1900||y>9999)return -1;
 int64_t d=year_days((int)y);for(int i=0;i<m;i++)d+=mdays((int)y,i);
 d+=(int64_t)t->tm_mday-1;time_t v=d*86400+(int64_t)t->tm_hour*3600+(int64_t)t->tm_min*60+t->tm_sec;
 struct tm *r=gmtime(&v);if(!r)return -1;*t=*r;return v;
}
/* C locale subset; unsupported conversions fail instead of emitting fake values. */
size_t strftime(char *restrict out,size_t cap,const char *restrict fmt,const struct tm *restrict t){
 if(!cap)return 0;
 size_t n=0;const char *p;char b[12];
 for(;*fmt;fmt++){
  int v=0,width=2;
  if(*fmt!='%'){b[0]=*fmt;b[1]=0;p=b;}
  else {++fmt;switch(*fmt){case '%':p="%";break;
   case 'Y':v=t->tm_year+1900;width=4;goto number;case 'm':v=t->tm_mon+1;goto number;case 'd':v=t->tm_mday;goto number;case 'H':v=t->tm_hour;goto number;case 'M':v=t->tm_min;goto number;case 'S':v=t->tm_sec;goto number;case 'j':v=t->tm_yday+1;width=3;goto number;case 'w':v=t->tm_wday;width=1;goto number;case 'Z':p="UTC";break;case 'z':p="+0000";break;
   default:out[0]=0;return 0;
   number: if(v<0||v>9999){out[0]=0;return 0;}b[width]=0;for(int i=width-1;i>=0;i--){b[i]=(char)('0'+v%10);v/=10;}p=b;break;
  }}
  size_t k=strlen(p);if(k>=cap-n){out[0]=0;return 0;}memcpy(out+n,p,k);n+=k;
 }out[n]=0;return n;
}
