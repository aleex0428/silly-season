
namespace rd {

uintptr_t ptr(uintptr_t at)
{
    uintptr_t v = 0;
    return rows::copy(&v, at, sizeof v) ? v : 0;
}
uint32_t u32(uintptr_t at)
{
    uint32_t v = 0;
    rows::copy(&v, at, sizeof v);
    return v;
}
int32_t i32(uintptr_t at) { return static_cast<int32_t>(u32(at)); }
uint16_t u16(uintptr_t at)
{
    uint16_t v = 0;
    rows::copy(&v, at, sizeof v);
    return v;
}
uint8_t u8(uintptr_t at)
{
    uint8_t v = 0;
    rows::copy(&v, at, sizeof v);
    return v;
}

size_t count(uintptr_t begin, uintptr_t end, size_t stride, size_t max)
{
    if (!begin || end < begin || (end - begin) % stride || (end - begin) / stride > max)
        return 0;
    return (end - begin) / stride;
}

}
