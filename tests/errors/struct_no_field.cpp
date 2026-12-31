// expect-error: у структурі 'Point' немає поля 'z'
struct Point { int x, y; };
int main() { Point p = {1, 2}; return p.z; }
