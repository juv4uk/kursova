// stage1-error: значення case повторюється
int main() {
    switch (1) {
        case 1: break;
        case 1: break;
    }
    return 0;
}
