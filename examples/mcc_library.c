#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <microos.h>
int main(void)
{
    printf("%d\n", abs(-42));
    printf("%d\n", toupper(109));
    printf("%d\n", isdigit(55));
    srand(7);
    for (int i = 0; i < 3; i++) {
        printf("%d\n", rand() % 100);
    }
    printf("%d\n", mos_argument());
    return 0;
}
