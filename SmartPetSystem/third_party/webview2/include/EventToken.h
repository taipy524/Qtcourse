/*
 * Minimal MinGW compatibility shim for the Windows SDK header EventToken.h.
 * WebView2.h only needs the standard EventRegistrationToken type from it.
 */
#ifndef __eventtoken_h__
#define __eventtoken_h__

typedef struct EventRegistrationToken {
    __int64 value;
} EventRegistrationToken;

#endif /* __eventtoken_h__ */
