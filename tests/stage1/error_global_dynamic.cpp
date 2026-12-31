// stage1-error: початкове значення глобальної змінної має бути сталим
int seed = 1;
int value = seed;

int main() {
    return value;
}
