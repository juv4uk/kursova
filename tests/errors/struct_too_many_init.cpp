// expect-error: забагато ініціалізаторів: у структурі 'Point' 2 пол(я)
struct Point { int x, y; };
int main() { Point p = {1, 2, 3}; return p.x; }
