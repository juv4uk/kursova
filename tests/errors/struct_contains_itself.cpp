// expect-error: структура не може містити саму себе
struct Node { int v; Node next; };
int main() { return 0; }
