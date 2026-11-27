#include <stdio.h>
#include <stdlib.h>
#include <microos.h>
static volatile unsigned counter = 10;
static volatile unsigned visits;
static int values[4] = {9, 1, 7, 3};
static int *volatile selected = &values[2];
static int compare(const void *a,const void *b){int x=*(const int*)a,y=*(const int*)b;return (x>y)-(x<y);}
int main(void){
    printf("initial: counter=%u visits=%u selected=%d\n",counter,visits,*selected);
    counter+=mos_argument(); visits++;
    qsort(values,4,sizeof values[0],compare);
    printf("updated: counter=%u visits=%u\n",counter,visits);
    printf("sorted: %d %d %d %d\n",values[0],values[1],values[2],values[3]);
    int key=7;int *found=bsearch(&key,values,4,sizeof values[0],compare);
    printf("search: %d\n",found?*found:-1);
    return 0;
}
