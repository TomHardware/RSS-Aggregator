/* Minimal EventToken.h compatible with the Windows Runtime ABI.
 * The Windows SDK is not installed in this environment; WebView2.h only needs
 * the EventRegistrationToken struct from this header.
 */
#ifndef EVENTTOKEN_H
#define EVENTTOKEN_H
typedef struct EventRegistrationToken {
    __int64 value;
} EventRegistrationToken;
#endif
