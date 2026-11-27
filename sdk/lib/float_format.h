/* Bounded %f formatter: binary64, round-to-nearest/even, 0..12 digits,
 * finite magnitude < 2^63. Integer math avoids double-rounding. */
static void fixed_double(sink *s,double value,unsigned precision,int upper){
 union {double d;uint64_t u;} b={.d=value};
 if(b.u>>63)out(s,'-');
 unsigned exp=(unsigned)((b.u>>52)&2047u);
 uint64_t sig=b.u&UINT64_C(0xfffffffffffff);
 if(exp==2047){const char *p=sig?(upper?"NAN":"nan"):(upper?"INF":"inf");while(*p)out(s,*p++);return;}
 if(exp)sig|=UINT64_C(1)<<52;
 int shift=exp?1075-(int)exp:1074;
 if(shift< -10){s->error=1;errno=ERANGE;return;}
 uint64_t whole=0,rem=0,scale=1,frac=0;
 for(unsigned i=0;i<precision;i++)scale*=10;
 if(shift<=0)whole=sig<<(-shift);
 else {
  if(shift<64){whole=sig>>shift;rem=sig&((UINT64_C(1)<<shift)-1);}else rem=sig;
  if(shift<128){
   __uint128_t product=(__uint128_t)rem*scale;
   frac=(uint64_t)(product>>shift);
   __uint128_t half=(__uint128_t)1<<(shift-1), residue=product-((__uint128_t)frac<<shift);
   if(residue>half||(residue==half&&((precision?frac:whole)&1)))frac++;
  }
  if(frac==scale){whole++;frac=0;}
 }
 number(s,whole,10,0);
 if(precision){out(s,'.');for(uint64_t place=scale/10;place;place/=10)out(s,(char)('0'+(frac/place)%10));}
}
