#undef assert
#ifdef NDEBUG
#define assert(e) ((void)0)
#else
void mos_assert_fail(const char *,const char *,int,const char *) __attribute__((noreturn));
#define assert(e) ((e)?(void)0:mos_assert_fail(#e,__FILE__,__LINE__,__func__))
#endif
