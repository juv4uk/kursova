// Ті самі "імпорти", що дає JS, але для рідної збірки-еталона.
#include <cstdio>

extern "C" void print_i32(int v) { std::printf("%d", v); }
extern "C" void print_bool(bool v) { std::fputs(v ? "true" : "false", stdout); }
