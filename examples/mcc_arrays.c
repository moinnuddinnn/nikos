#include <stdio.h>
#include <stdlib.h>

int square(int x) {
    return x * x;
}

int distance(int a, int b) {
    return abs(a - b);
}

int main(void) {
    int values[5] = {3, -2, 7, 1, 4};
    int sum = 0;
    for (int i = 0; i < 5; i++) {
        values[i] = square(values[i]);
        sum = sum + values[i];
        printf("%d\n", values[i]);
    }
    printf("%d\n", sum);
    printf("%d\n", distance(values[0], values[1]));
    return 0;
}
