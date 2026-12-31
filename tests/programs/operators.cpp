// Арифметика, ділення від'ємних, складене присвоєння, ++/--, bool <-> int.
extern "C" void print_i32(int v);
extern "C" void print_bool(bool b);
extern "C" int putchar(int c);

void show(int v) { print_i32(v); putchar(' '); }

int main() {
    show(7 / 2);
    show(-7 / 2);
    show(-7 % 3);
    show(7 % -3);
    show(2 + 3 * 4 - 10 / 5);
    show(-(-5));
    show(+3);

    int a = 10;
    a += 5; show(a);
    a -= 3; show(a);
    a *= 2; show(a);
    a /= 5; show(a);
    a %= 3; show(a);

    int i = 5;
    show(i++);
    show(i);
    show(++i);
    show(i--);
    show(--i);
    putchar('\n');

    bool b = 42;          // ненульове -> true
    print_bool(b); putchar(' ');
    int fromBool = true + true;
    show(fromBool);
    bool c = 0;
    print_bool(!c); putchar(' ');
    print_bool(3 < 4 == true); putchar(' ');
    b += 0;               // складене присвоєння в bool
    print_bool(b);
    putchar('\n');

    int x, y;
    x = y = 9;            // присвоєння — вираз, правоасоціативне
    show(x + y);
    show(1 < 2);
    show(2 <= 1);
    show(5 != 5);
    putchar('\n');
    return 42;
}
