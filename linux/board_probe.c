// A normal process on the upstream virtual board has no TEE. Its absence
// must remain observable, including when a PC's virtual chip is supported.
// chip/teec.c ignores its context on the virtual board.
extern unsigned TEEC_InitializeContext(const char *, void *);
extern void TEEC_FinalizeContext(void *);
enum { TEEC_SUCCESS = 0, TEEC_FAIL = 0xffff5002u };
#include <stdio.h>
#include <unistd.h>

extern unsigned TEEC_GetTEEVersion(void);

int main(void)
{
    if (access("/dev/msh_tee", F_OK) == 0)
        return 41;
    if (TEEC_GetTEEVersion() != 0)
        return 42;
    unsigned result = TEEC_InitializeContext(NULL, NULL);
    if (result == TEEC_SUCCESS)
        TEEC_FinalizeContext(NULL);
    if (result != TEEC_FAIL)
        return 43;
    puts("virtual PC: no hardware TEE, TEEC_FAIL");
    return 0;
}
