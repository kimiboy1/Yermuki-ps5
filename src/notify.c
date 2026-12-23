#include "yermuki.h"

extern int sceKernelSendNotificationRequest(int device, void *request, int size, int flags);

void yermuki_notify(const char *msg)
{
    char req[3120];
    int i;
    for (i = 0; i < 3120; i++) req[i] = 0;
    if (!msg) return;
    for (i = 0; msg[i] && i < 3074; i++)
        req[45 + i] = msg[i];
    sceKernelSendNotificationRequest(0, req, sizeof(req), 0);
}
