#include "../config.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <cstdint>
#include <tcl.h>
#include <rsvisa/visa.h>
static_assert(sizeof(ViStatus) == 4 && sizeof(ViUInt32) == 4 && sizeof(ViSession) == 4,
              "VISA 32-bit types must match the library ABI");
#define NS_PREFIX PACKAGE_NAME"::"
#define STATUS_TXT_LEN 100

// Forward declarations for command functions using modern Tcl object API
extern "C" {
    // Package initialization and unload
    int Rsvisa_Init(Tcl_Interp *interp);
    int rsvisa_Init(Tcl_Interp *interp);  // Tcl 9 lowercase alias
    int Rsvisa_Unload(Tcl_Interp *interp, int flags);

    // Command implementations
    int GetResourceManager(ClientData clientData, Tcl_Interp *interp, int objc, Tcl_Obj *const objv[]);
    int OpenResource(ClientData clientData, Tcl_Interp *interp, int objc, Tcl_Obj *const objv[]);
    int CloseResource(ClientData clientData, Tcl_Interp *interp, int objc, Tcl_Obj *const objv[]);
    int Idn(ClientData clientData, Tcl_Interp *interp, int objc, Tcl_Obj *const objv[]);
    int Stb(ClientData clientData, Tcl_Interp *interp, int objc, Tcl_Obj *const objv[]);
    int WriteRead(ClientData clientData, Tcl_Interp *interp, int objc, Tcl_Obj *const objv[]);
    int WriteReadBin(ClientData clientData, Tcl_Interp *interp, int objc, Tcl_Obj *const objv[]);
    int Write(ClientData clientData, Tcl_Interp *interp, int objc, Tcl_Obj *const objv[]);
    int Read(ClientData clientData, Tcl_Interp *interp, int objc, Tcl_Obj *const objv[]);
    int SetAttribute(ClientData clientData, Tcl_Interp *interp, int objc, Tcl_Obj *const objv[]);
    int GetAttribute(ClientData clientData, Tcl_Interp *interp, int objc, Tcl_Obj *const objv[]);
    int SetTimeout(ClientData clientData, Tcl_Interp *interp, int objc, Tcl_Obj *const objv[]);
    int GetTimeout(ClientData clientData, Tcl_Interp *interp, int objc, Tcl_Obj *const objv[]);
}

/* Read one complete response into the interp result.
 * viRead returns VI_SUCCESS_MAX_CNT when the buffer is full and more data
 * follows, so keep reading until the response is complete (VI_SUCCESS: END
 * received, VI_SUCCESS_TERM_CHAR: termination character received). Negative
 * status codes are errors; other positive codes are warnings. */
static int ReadResponse(Tcl_Interp *interp, ViSession vi, size_t chunk) {
    ViStatus status;
    ViUInt32 returnCount;
    char statusTxt[STATUS_TXT_LEN];

    size_t total = chunk;
    size_t sum = 0;
    unsigned char* buf = (unsigned char*) malloc(total);
    if (buf == NULL) {
        Tcl_SetObjResult(interp, Tcl_NewStringObj("Out of memory", -1));
        return TCL_ERROR;
    }

    while (1) {
        if (total - sum < chunk) {
            total *= 2;
            unsigned char* newbuf = (unsigned char*) realloc(buf, total);
            if (newbuf == NULL) {
                free(buf);
                Tcl_SetObjResult(interp, Tcl_NewStringObj("Out of memory", -1));
                return TCL_ERROR;
            }
            buf = newbuf;
        }

        returnCount = 0;
        status = viRead(vi, (ViBuf)(buf + sum), (ViUInt32)chunk, &returnCount);
        sum += returnCount;
        if (status < VI_SUCCESS) {
            free(buf);
            snprintf(statusTxt, STATUS_TXT_LEN, "VISA read error: %ld", (long)status);
            Tcl_SetObjResult(interp, Tcl_NewStringObj(statusTxt, -1));
            return TCL_ERROR;
        }
        if (status != VI_SUCCESS_MAX_CNT) break;
    }

    Tcl_SetObjResult(interp, Tcl_NewByteArrayObj(buf, sum));
    free(buf);
    return TCL_OK;
}

int GetResourceManager(ClientData clientData, Tcl_Interp *interp, int objc, Tcl_Obj *const objv[]) {
    ViStatus status = VI_SUCCESS;
    ViSession rmHandle;
    char statusTxt[STATUS_TXT_LEN];

    if (objc != 1) {
        Tcl_WrongNumArgs(interp, 1, objv, "");
        return TCL_ERROR;
    }

    // Open Resource manager first
    status = viOpenDefaultRM (&rmHandle);
    if (status >= VI_SUCCESS) {
        Tcl_SetObjResult(interp, Tcl_NewLongObj(rmHandle));
        return TCL_OK;
    } else {
        snprintf(statusTxt, STATUS_TXT_LEN, "VISA Error: %ld", (long)status);
        Tcl_SetObjResult(interp, Tcl_NewStringObj(statusTxt, -1));
        return TCL_ERROR;
    }
}

int OpenResource(ClientData clientData, Tcl_Interp *interp, int objc, Tcl_Obj *const objv[]) {
    ViStatus status = VI_SUCCESS;
    ViSession rmHandle, scopeHandle;
    char statusTxt[STATUS_TXT_LEN];
    long rmHandleLong;
    char* resourceUri;

    if (objc != 3) {
        Tcl_WrongNumArgs(interp, 1, objv, "resourceManager resourceUri");
        return TCL_ERROR;
    }

    // Get resource manager handle
    if (Tcl_GetLongFromObj(interp, objv[1], &rmHandleLong) != TCL_OK) {
        return TCL_ERROR;
    }
    rmHandle = (ViSession)rmHandleLong;

    // Get resource URI string
    resourceUri = Tcl_GetString(objv[2]);

    status = viOpen(rmHandle, resourceUri, VI_NULL, VI_NULL, &scopeHandle);
    if (status < VI_SUCCESS) {
        snprintf(statusTxt, STATUS_TXT_LEN, "VISA Error: %ld", (long)status);
        Tcl_SetObjResult(interp, Tcl_NewStringObj(statusTxt, -1));
        return TCL_ERROR;
    }

    status = viClear(scopeHandle); //clear instrument's io buffers
    if (status >= VI_SUCCESS) {
        Tcl_SetObjResult(interp, Tcl_NewLongObj(scopeHandle));
        return TCL_OK;
    } else {
        viClose(scopeHandle); //the caller never gets the handle, don't leak the session
        snprintf(statusTxt, STATUS_TXT_LEN, "VISA Error: %ld", (long)status);
        Tcl_SetObjResult(interp, Tcl_NewStringObj(statusTxt, -1));
        return TCL_ERROR;
    }
}

int CloseResource(ClientData clientData, Tcl_Interp *interp, int objc, Tcl_Obj *const objv[]) {
    ViStatus status = VI_SUCCESS;
    ViSession scopeHandle;
    char statusTxt[STATUS_TXT_LEN];
    long scopeHandleLong;

    if (objc != 2) {
        Tcl_WrongNumArgs(interp, 1, objv, "instrumentHandle");
        return TCL_ERROR;
    }

    if (Tcl_GetLongFromObj(interp, objv[1], &scopeHandleLong) != TCL_OK) {
        return TCL_ERROR;
    }
    scopeHandle = (ViSession)scopeHandleLong;

    status = viClose(scopeHandle);

    if (status >= VI_SUCCESS) {
        return TCL_OK;
    } else {
        snprintf(statusTxt, STATUS_TXT_LEN, "VISA Error: %ld", (long)status);
        Tcl_SetObjResult(interp, Tcl_NewStringObj(statusTxt, -1));
        return TCL_ERROR;
    }
}

int Idn(ClientData clientData, Tcl_Interp *interp, int objc, Tcl_Obj *const objv[]) {
    char idnQuery[] = "*IDN?\n";
    ViStatus status = VI_SUCCESS;
    char statusTxt[STATUS_TXT_LEN];

    ViSession scopeHandle;
    long scopeHandleLong;

    if (objc != 2) {
        Tcl_WrongNumArgs(interp, 1, objv, "instrumentHandle");
        return TCL_ERROR;
    }

    if (Tcl_GetLongFromObj(interp, objv[1], &scopeHandleLong) != TCL_OK) {
        return TCL_ERROR;
    }
    scopeHandle = (ViSession)scopeHandleLong;

    status = viWrite(scopeHandle, (ViBuf)idnQuery, (ViUInt32)strlen(idnQuery), VI_NULL);
    if (status < VI_SUCCESS) {
        snprintf(statusTxt, STATUS_TXT_LEN, "VISA write error: %ld", (long)status);
        Tcl_SetObjResult(interp, Tcl_NewStringObj(statusTxt, -1));
        return TCL_ERROR;
    }

    return ReadResponse(interp, scopeHandle, 1024);
}

int Stb(ClientData clientData, Tcl_Interp *interp, int objc, Tcl_Obj *const objv[]) {
    ViStatus status = VI_SUCCESS;
    char statusTxt[STATUS_TXT_LEN];

    ViSession scopeHandle;
    long scopeHandleLong;

    if (objc != 2) {
        Tcl_WrongNumArgs(interp, 1, objv, "instrumentHandle");
        return TCL_ERROR;
    }

    if (Tcl_GetLongFromObj(interp, objv[1], &scopeHandleLong) != TCL_OK) {
        return TCL_ERROR;
    }
    scopeHandle = (ViSession)scopeHandleLong;

    ViUInt16 stb;
    status = viReadSTB(scopeHandle, &stb);

    if (status >= VI_SUCCESS) {
        Tcl_SetObjResult(interp, Tcl_NewIntObj(stb));
        return TCL_OK;
    } else {
        snprintf(statusTxt, STATUS_TXT_LEN, "VISA Error: %ld", (long)status);
        Tcl_SetObjResult(interp, Tcl_NewStringObj(statusTxt, -1));
        return TCL_ERROR;
    }
}

int _WriteRead(size_t buflen, Tcl_Interp *interp, int objc, Tcl_Obj *const objv[]) {
    ViStatus status = VI_SUCCESS;
    char statusTxt[STATUS_TXT_LEN];

    ViSession scopeHandle;
    long scopeHandleLong;

    char* cmd;

    if (objc != 3) {
        Tcl_WrongNumArgs(interp, 1, objv, "instrumentHandle command");
        return TCL_ERROR;
    }

    if (Tcl_GetLongFromObj(interp, objv[1], &scopeHandleLong) != TCL_OK) {
        return TCL_ERROR;
    }
    scopeHandle = (ViSession)scopeHandleLong;

    cmd = Tcl_GetString(objv[2]);

    status = viWrite(scopeHandle, (ViBuf)cmd, (ViUInt32)strlen(cmd), VI_NULL);
    if (status < VI_SUCCESS) {
        snprintf(statusTxt, STATUS_TXT_LEN, "VISA write error: %ld", (long)status);
        Tcl_SetObjResult(interp, Tcl_NewStringObj(statusTxt, -1));
        return TCL_ERROR;
    }

    return ReadResponse(interp, scopeHandle, buflen);
}

int WriteRead(ClientData clientData, Tcl_Interp *interp, int objc, Tcl_Obj *const objv[]) {
    return _WriteRead(1024, interp, objc, objv);
}

int WriteReadBin(ClientData clientData, Tcl_Interp *interp, int objc, Tcl_Obj *const objv[]) {
    return _WriteRead(1000000, interp, objc, objv);
}

int Write(ClientData clientData, Tcl_Interp *interp, int objc, Tcl_Obj *const objv[]) {
    ViStatus status = VI_SUCCESS;
    char statusTxt[STATUS_TXT_LEN];

    ViSession scopeHandle;
    long scopeHandleLong;

    char* cmd;

    if (objc != 3) {
        Tcl_WrongNumArgs(interp, 1, objv, "instrumentHandle command");
        return TCL_ERROR;
    }

    if (Tcl_GetLongFromObj(interp, objv[1], &scopeHandleLong) != TCL_OK) {
        return TCL_ERROR;
    }
    scopeHandle = (ViSession)scopeHandleLong;

    cmd = Tcl_GetString(objv[2]);

    status = viWrite(scopeHandle, (ViBuf)cmd, (ViUInt32)strlen(cmd), VI_NULL);

    if (status >= VI_SUCCESS) {
        return TCL_OK;
    } else {
        snprintf(statusTxt, STATUS_TXT_LEN, "VISA Error: %ld", (long)status);
        Tcl_SetObjResult(interp, Tcl_NewStringObj(statusTxt, -1));
        return TCL_ERROR;
    }
}

int Read(ClientData clientData, Tcl_Interp *interp, int objc, Tcl_Obj *const objv[]) {
    ViSession scopeHandle;
    long scopeHandleLong;

    if (objc != 2) {
        Tcl_WrongNumArgs(interp, 1, objv, "instrumentHandle");
        return TCL_ERROR;
    }

    if (Tcl_GetLongFromObj(interp, objv[1], &scopeHandleLong) != TCL_OK) {
        return TCL_ERROR;
    }
    scopeHandle = (ViSession)scopeHandleLong;

    return ReadResponse(interp, scopeHandle, 1024);
}

int SetAttribute(ClientData clientData, Tcl_Interp *interp, int objc, Tcl_Obj *const objv[]) {
    ViStatus status = VI_SUCCESS;
    char statusTxt[STATUS_TXT_LEN];

    ViSession scopeHandle;
    long scopeHandleLong;
    int attr, value;

    if (objc != 4) {
        Tcl_WrongNumArgs(interp, 1, objv, "instrumentHandle attribute value");
        return TCL_ERROR;
    }

    if (Tcl_GetLongFromObj(interp, objv[1], &scopeHandleLong) != TCL_OK) {
        return TCL_ERROR;
    }
    scopeHandle = (ViSession)scopeHandleLong;

    if (Tcl_GetIntFromObj(interp, objv[2], &attr) != TCL_OK) {
        return TCL_ERROR;
    }

    if (Tcl_GetIntFromObj(interp, objv[3], &value) != TCL_OK) {
        return TCL_ERROR;
    }

    status = viSetAttribute(scopeHandle, (ViAttr) attr, (ViAttrState) value);
    if (status < VI_SUCCESS) {
        snprintf(statusTxt, STATUS_TXT_LEN, "VISA set attribute error: %ld", (long)status);
        Tcl_SetObjResult(interp, Tcl_NewStringObj(statusTxt, -1));
        return TCL_ERROR;
    }

    return TCL_OK;
}

int GetAttribute(ClientData clientData, Tcl_Interp *interp, int objc, Tcl_Obj *const objv[]) {
    ViStatus status = VI_SUCCESS;
    char statusTxt[STATUS_TXT_LEN];

    ViSession scopeHandle;
    long scopeHandleLong;
    int attr;

    int64_t value = 0;

    if (objc != 3) {
        Tcl_WrongNumArgs(interp, 1, objv, "instrumentHandle attribute");
        return TCL_ERROR;
    }

    if (Tcl_GetLongFromObj(interp, objv[1], &scopeHandleLong) != TCL_OK) {
        return TCL_ERROR;
    }
    scopeHandle = (ViSession)scopeHandleLong;

    if (Tcl_GetIntFromObj(interp, objv[2], &attr) != TCL_OK) {
        return TCL_ERROR;
    }

    status = viGetAttribute(scopeHandle, (ViAttr) attr, &value);
    if (status < VI_SUCCESS) {
        snprintf(statusTxt, STATUS_TXT_LEN, "VISA get attribute error: %ld", (long)status);
        Tcl_SetObjResult(interp, Tcl_NewStringObj(statusTxt, -1));
        return TCL_ERROR;
    }

    Tcl_SetObjResult(interp, Tcl_NewLongObj((long) value));

    return TCL_OK;
}

int SetTimeout(ClientData clientData, Tcl_Interp *interp, int objc, Tcl_Obj *const objv[]) {
    ViStatus status = VI_SUCCESS;
    char statusTxt[STATUS_TXT_LEN];

    ViSession scopeHandle;
    long scopeHandleLong;
    int timeout;

    if (objc != 3) {
        Tcl_WrongNumArgs(interp, 1, objv, "instrumentHandle timeout");
        return TCL_ERROR;
    }

    if (Tcl_GetLongFromObj(interp, objv[1], &scopeHandleLong) != TCL_OK) {
        return TCL_ERROR;
    }
    scopeHandle = (ViSession)scopeHandleLong;

    if (Tcl_GetIntFromObj(interp, objv[2], &timeout) != TCL_OK) {
        return TCL_ERROR;
    }

    status = viSetAttribute(scopeHandle, VI_ATTR_TMO_VALUE, (ViAttrState) timeout);
    if (status < VI_SUCCESS) {
        snprintf(statusTxt, STATUS_TXT_LEN, "VISA set timeout error: %ld", (long)status);
        Tcl_SetObjResult(interp, Tcl_NewStringObj(statusTxt, -1));
        return TCL_ERROR;
    }

    return TCL_OK;
}

int GetTimeout(ClientData clientData, Tcl_Interp *interp, int objc, Tcl_Obj *const objv[]) {
    ViStatus status = VI_SUCCESS;
    char statusTxt[STATUS_TXT_LEN];

    ViSession scopeHandle;
    long scopeHandleLong;

    int64_t timeout = 0;

    if (objc != 2) {
        Tcl_WrongNumArgs(interp, 1, objv, "instrumentHandle");
        return TCL_ERROR;
    }

    if (Tcl_GetLongFromObj(interp, objv[1], &scopeHandleLong) != TCL_OK) {
        return TCL_ERROR;
    }
    scopeHandle = (ViSession)scopeHandleLong;

    status = viGetAttribute(scopeHandle, VI_ATTR_TMO_VALUE, &timeout);
    if (status < VI_SUCCESS) {
        snprintf(statusTxt, STATUS_TXT_LEN, "VISA get timeout error: %ld", (long)status);
        Tcl_SetObjResult(interp, Tcl_NewStringObj(statusTxt, -1));
        return TCL_ERROR;
    }

    Tcl_SetObjResult(interp, Tcl_NewLongObj((long) timeout));

    return TCL_OK;
}



int Rsvisa_Init(Tcl_Interp *interp) {
    if (Tcl_InitStubs(interp, "8.6-", 0) == NULL)
        return TCL_ERROR;
    
    // create namespace
    if (Tcl_CreateNamespace(interp, NS_PREFIX, NULL, NULL) == NULL) {
        return TCL_ERROR;
    }

    // Register commands using modern Tcl_CreateObjCommand
    Tcl_CreateObjCommand(interp, NS_PREFIX "GetResourceManager", GetResourceManager, NULL, NULL);
    Tcl_CreateObjCommand(interp, NS_PREFIX "OpenResource",       OpenResource,       NULL, NULL);
    Tcl_CreateObjCommand(interp, NS_PREFIX "CloseResource",      CloseResource,      NULL, NULL);
    Tcl_CreateObjCommand(interp, NS_PREFIX "Idn",                Idn,                NULL, NULL);
    Tcl_CreateObjCommand(interp, NS_PREFIX "Stb",                Stb,                NULL, NULL);
    Tcl_CreateObjCommand(interp, NS_PREFIX "WriteRead",          WriteRead,          NULL, NULL);
    Tcl_CreateObjCommand(interp, NS_PREFIX "WriteReadBin",       WriteReadBin,       NULL, NULL);
    Tcl_CreateObjCommand(interp, NS_PREFIX "Write",              Write,              NULL, NULL);
    Tcl_CreateObjCommand(interp, NS_PREFIX "Read",               Read,               NULL, NULL);
    Tcl_CreateObjCommand(interp, NS_PREFIX "SetAttribute",       SetAttribute,       NULL, NULL);
    Tcl_CreateObjCommand(interp, NS_PREFIX "GetAttribute",       GetAttribute,       NULL, NULL);
    Tcl_CreateObjCommand(interp, NS_PREFIX "SetTimeout",         SetTimeout,         NULL, NULL);
    Tcl_CreateObjCommand(interp, NS_PREFIX "GetTimeout",         GetTimeout,         NULL, NULL);

    // provide package
    if (Tcl_PkgProvide(interp, PACKAGE_NAME, PACKAGE_VERSION) != TCL_OK) {
        return TCL_ERROR;
    }

    return TCL_OK;
}

int Rsvisa_Unload(Tcl_Interp *interp, int flags) {
    // destroy operation.
    return TCL_OK;
}

/* Tcl 9 lowercase alias */
extern "C" int rsvisa_Init(Tcl_Interp *interp) {
    return Rsvisa_Init(interp);
}
