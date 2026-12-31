// stage1-error: початкове значення глобальної змінної має бути сталим
int mutable_value = 5;
int computed_value = mutable_value + 1;

int main() {
    return computed_value;
}
