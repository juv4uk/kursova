// expect-error: у switch уже є default
int main() { switch (1) { default: break; default: break; } return 0; }
