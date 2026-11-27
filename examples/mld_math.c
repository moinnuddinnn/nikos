int bias=7;
unsigned visits;
int *bias_pointer=&bias;
int sum_squares(const int *a,unsigned n){
    int sum=0;
    for(unsigned i=0;i<n;i++)sum+=a[i]*a[i];
    visits++;
    return sum;
}
