// stage1-error: немає такого поля структури
struct Point {
    int x;
};

int main() {
    Point points[2];
    return points[0].missing;
}
