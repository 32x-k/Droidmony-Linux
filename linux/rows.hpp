// The ARM64 Mesa layer keeps Macmony's rows.hpp. Check these formulas
// against the selected host ICD in the guest namespace before each boot.
#pragma once
static inline u32 hr_row(u32 width,u32 bytes)
{
#ifdef DM_RADV
    return (width*bytes+255)&~255u;
#else
    return (((width+3)&~3u)*bytes+63)&~63u;
#endif
}
static inline u32 hr_rows(u32 height)
{
#ifdef DM_RADV
    return height;
#else
    return (height+3)&~3u;
#endif
}
static inline u64 hr_second(u32 stride,u32 height)
{
    return (u64)stride*hr_rows(height);
}
static inline u64 hr_two_planes(u32 stride,u32 height)
{
    return hr_second(stride,height)+(u64)stride*hr_rows((height+1)/2);
}
