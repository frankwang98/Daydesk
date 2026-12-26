#define UNICODE
#define _UNICODE
#include <windows.h>
#include <shlobj.h>
#include <stdlib.h>
#include <stdio.h>
#include <wchar.h>
#include <string.h>
#include "controls.h"
#include "../Desk.h"

static BOOL ready, unsaved, loading_note;
static wchar_t today[11];
static int view;
static HINSTANCE app_instance;
static const wchar_t *labels[]={L"今天",L"本周",L"以后",L"已完成"};

static void *allocate(size_t count,size_t size) {
    void *p=calloc(count,size);
    if(!p){MessageBoxW(NULL,L"内存不足",L"Daydesk",MB_ICONERROR);ExitProcess(1);}
    return p;
}
static wchar_t *wide(const char *text) {
    int n=MultiByteToWideChar(CP_UTF8,0,text,-1,NULL,0);
    if(n<=0)return allocate(1,sizeof(wchar_t));
    wchar_t *r=allocate(n,sizeof(wchar_t));MultiByteToWideChar(CP_UTF8,0,text,-1,r,n);return r;
}
static const char *request(int action,size_t index,const wchar_t *value) {
    int n=WideCharToMultiByte(CP_UTF8,0,value,-1,NULL,0,NULL,NULL);
    if(n<=0)return "!UTF-8 conversion error";
    char *text=allocate(n,1);WideCharToMultiByte(CP_UTF8,0,value,-1,text,n,NULL,NULL);
    const char *r=desk(action,index,text);free(text);return r;
}
static BOOL success(HWND dialog,const char *reply) {
    if(*reply=='=')return TRUE;
    wchar_t *e=wide(reply+1);MessageBoxW(dialog,e,L"Daydesk",MB_ICONERROR);free(e);return FALSE;
}
static void label(HWND dialog,int id,const char *text) {
    wchar_t *w=wide(text);SetDlgItemTextW(dialog,id,w);free(w);
}
static wchar_t *read_text(HWND control) {
    int n=GetWindowTextLengthW(control);
    wchar_t *v=allocate((size_t)n+1,sizeof(wchar_t));GetWindowTextW(control,v,n+1);return v;
}
static void local_date(wchar_t date[11]) {
    SYSTEMTIME t;GetLocalTime(&t);swprintf(date,11,L"%04u-%02u-%02u",t.wYear,t.wMonth,t.wDay);
}
static void set_note(HWND dialog,const char *text) {
    wchar_t *note=wide(text);size_t n=wcslen(note),j=0;
    wchar_t *lines=allocate(2*n+1,sizeof(wchar_t));
    for(size_t i=0;i<n;i++) {
        if(note[i]==L'\n' && (!i||note[i-1]!=L'\r'))lines[j++]=L'\r';
        lines[j++]=note[i];
    }
    loading_note=TRUE;SetDlgItemTextW(dialog,ID_NOTE,lines);loading_note=FALSE;
    unsaved=FALSE;SetDlgItemTextW(dialog,ID_STATUS,L"已保存到本机");
    free(lines);free(note);
}
static BOOL save_note(HWND dialog) {
    if(loading_note)return TRUE;
    wchar_t *value=read_text(GetDlgItem(dialog,ID_NOTE));
    wchar_t *out=value;
    for(wchar_t *p=value;*p;p++)if(*p!=L'\r'||p[1]!=L'\n')*out++=*p;
    *out=0;const char *r=request(DESK_NOTE,0,value);
    unsaved=*r=='!';
    if(unsaved)label(dialog,ID_STATUS,r+1);
    else SetDlgItemTextW(dialog,ID_STATUS,L"已自动保存");
    free(value);return !unsaved;
}
static void refresh(HWND dialog,int selected) {
    HWND list=GetDlgItem(dialog,ID_TASKS);
    SendMessageW(list,LB_RESETCONTENT,0,0);
    int count=atoi(desk(DESK_COUNT,0,"")+1);
    HDC dc=GetDC(list);HGDIOBJ previous=SelectObject(dc,(HFONT)SendMessageW(list,WM_GETFONT,0,0));
    int extent=0;
    for(int i=0;i<count;i++) {
        const char *r=desk(DESK_ITEM,(size_t)i,"");
        if(*r!='='||strlen(r)<4)continue;
        wchar_t *text=wide(r+4);size_t n=wcslen(text);
        wchar_t *row=allocate(n+8,sizeof(wchar_t));
        swprintf(row,n+8,L"%ls%ls %ls",r[1]=='+'?L"☑":L"☐",r[2]=='*'?L" ★":L"",text);
        SendMessageW(list,LB_ADDSTRING,0,(LPARAM)row);
        SIZE size;if(GetTextExtentPoint32W(dc,row,(int)wcslen(row),&size)&&size.cx>extent)extent=size.cx;
        free(row);free(text);
    }
    SelectObject(dc,previous);ReleaseDC(list,dc);
    SendMessageW(list,LB_SETHORIZONTALEXTENT,extent+8,0);
    if(count)SendMessageW(list,LB_SETCURSEL,selected<0?0:selected<count?selected:count-1,0);
    label(dialog,ID_PROGRESS,desk(DESK_SUMMARY,0,"")+1);
    EnableWindow(GetDlgItem(dialog,ID_UNDO),strcmp(desk(DESK_CAN_UNDO,0,"")+1,"1")==0);
    EnableWindow(GetDlgItem(dialog,ID_FOCUS),view==0&&count>0);
    EnableWindow(GetDlgItem(dialog,ID_EDIT),count>0);
    EnableWindow(GetDlgItem(dialog,ID_MOVE),count>0);
    EnableWindow(GetDlgItem(dialog,ID_REMOVE),count>0);
    EnableWindow(GetDlgItem(dialog,ID_TOGGLE),count>0);
    wchar_t *day=wide(desk(DESK_DAY_LABEL,0,"")+1);
    SetDlgItemTextW(dialog,ID_DATE,day);SetDlgItemTextW(dialog,ID_DAYHEADER,today);
    EnableWindow(GetDlgItem(dialog,ID_NEXT),wcscmp(day,today)<0);
    EnableWindow(GetDlgItem(dialog,ID_TODAY),wcscmp(day,today)!=0);
    free(day);
}
static BOOL load(HWND dialog) {
    PWSTR root=NULL;
    if(FAILED(SHGetKnownFolderPath(&FOLDERID_LocalAppData,0,NULL,&root))){
        MessageBoxW(dialog,L"无法定位本地应用数据目录",L"Daydesk",MB_ICONERROR);return FALSE;}
    size_t capacity=wcslen(root)+32;
    wchar_t *path=allocate(capacity,sizeof(wchar_t));
    swprintf(path,capacity,L"%ls\\Daydesk",root);CoTaskMemFree(root);
    if(!CreateDirectoryW(path,NULL)&&GetLastError()!=ERROR_ALREADY_EXISTS){
        free(path);MessageBoxW(dialog,L"无法创建数据目录",L"Daydesk",MB_ICONERROR);return FALSE;}
    wcscat(path,L"\\board.txt");const char *r=request(DESK_LOAD,0,path);free(path);
    if(!success(dialog,r))return FALSE;
    local_date(today);r=request(DESK_TODAY,0,today);
    if(!success(dialog,r))return FALSE;
    SendDlgItemMessageW(dialog,ID_NOTE,EM_SETLIMITTEXT,0,0);
    set_note(dialog,r+1);
    for(int i=0;i<4;i++)SendDlgItemMessageW(dialog,ID_VIEW,CB_ADDSTRING,0,(LPARAM)labels[i]);
    SendDlgItemMessageW(dialog,ID_VIEW,CB_SETCURSEL,0,0);
    refresh(dialog,0);SetFocus(GetDlgItem(dialog,ID_DRAFT));SetTimer(dialog,1,60000,NULL);
    return TRUE;
}
static void check_date(HWND dialog) {
    wchar_t date[11];local_date(date);
    if(!wcscmp(date,today)||(unsaved&&!save_note(dialog)))return;
    const char *r=request(DESK_TODAY,0,date);
    if(success(dialog,r)){wcscpy(today,date);set_note(dialog,r+1);refresh(dialog,0);}
}
static void add_task(HWND dialog) {
    HWND control=GetDlgItem(dialog,ID_DRAFT);
    wchar_t *value=read_text(control);
    if(*value&&success(dialog,request(DESK_ADD,0,value))){
        SetWindowTextW(control,L"");
        if(view==3){view=0;desk(DESK_VIEW,0,"");SendDlgItemMessageW(dialog,ID_VIEW,CB_SETCURSEL,0,0);}
        refresh(dialog,0);SetFocus(control);
    }
    free(value);
}
struct EditState {wchar_t *initial; wchar_t *result;};
static INT_PTR CALLBACK edit_handler(HWND dialog,UINT msg,WPARAM w,LPARAM l) {
    struct EditState *state=(struct EditState*)GetWindowLongPtrW(dialog,DWLP_USER);
    if(msg==WM_INITDIALOG){
        state=(struct EditState*)l;SetWindowLongPtrW(dialog,DWLP_USER,(LONG_PTR)state);
        SetDlgItemTextW(dialog,ID_EDIT_TEXT,state->initial);return TRUE;
    }
    if(msg==WM_COMMAND&&LOWORD(w)==IDOK){
        state->result=read_text(GetDlgItem(dialog,ID_EDIT_TEXT));EndDialog(dialog,IDOK);return TRUE;
    }
    if(msg==WM_CLOSE||(msg==WM_COMMAND&&LOWORD(w)==IDCANCEL)){EndDialog(dialog,IDCANCEL);return TRUE;}
    return FALSE;
}
static void edit_task(HWND dialog,int i) {
    const char *r=desk(DESK_TITLE,(size_t)i,"");if(!success(dialog,r))return;
    struct EditState state={wide(r+1),NULL};
    INT_PTR answer=DialogBoxParamW(app_instance,MAKEINTRESOURCEW(ID_EDIT_DIALOG),dialog,edit_handler,(LPARAM)&state);
    if(answer==IDOK&&state.result&&success(dialog,request(DESK_EDIT,(size_t)i,state.result)))refresh(dialog,i);
    free(state.result);free(state.initial);
}
static void move_task(HWND dialog,int i) {
    HMENU menu=CreatePopupMenu();
    AppendMenuW(menu,MF_STRING,1,L"今天");AppendMenuW(menu,MF_STRING,2,L"本周");AppendMenuW(menu,MF_STRING,3,L"以后");
    RECT rect;GetWindowRect(GetDlgItem(dialog,ID_MOVE),&rect);
    int n=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY,rect.left,rect.bottom,0,dialog,NULL);
    DestroyMenu(menu);
    if(n>0&&n<=3){char v[2]={(char)('0'+n-1),0};if(success(dialog,desk(DESK_MOVE,(size_t)i,v)))refresh(dialog,i);}
}
static void copy_report(HWND dialog) {
    if(unsaved&&!save_note(dialog))return;
    const char *r=desk(DESK_REPORT,0,"");if(!success(dialog,r))return;
    wchar_t *text=wide(r+1);size_t len=wcslen(text);
    // Convert LF to CRLF for native clipboard consumers.
    HGLOBAL mem=GlobalAlloc(GMEM_MOVEABLE,(2*len+1)*sizeof(wchar_t));
    if(!mem){free(text);return;}
    wchar_t *dest=GlobalLock(mem);if(!dest){GlobalFree(mem);free(text);return;}
    size_t j=0;for(size_t i=0;i<len;i++){if(text[i]==L'\n'&&(!i||text[i-1]!=L'\r'))dest[j++]=L'\r';dest[j++]=text[i];}
    dest[j]=0;GlobalUnlock(mem);free(text);
    if(OpenClipboard(dialog)){
        EmptyClipboard();if(SetClipboardData(CF_UNICODETEXT,mem)){
            mem=NULL;SetDlgItemTextW(dialog,ID_STATUS,L"已复制 Markdown 工作总结");
        }CloseClipboard();
    }
    if(mem){GlobalFree(mem);MessageBoxW(dialog,L"无法写入剪贴板",L"Daydesk",MB_ICONERROR);}
}
static INT_PTR CALLBACK handler(HWND dialog,UINT message,WPARAM w,LPARAM l) {
    if(message==WM_INITDIALOG){
        ready=load(dialog);if(!ready)EndDialog(dialog,1);return TRUE;}
    if(message==WM_CLOSE||(message==WM_COMMAND&&LOWORD(w)==IDCANCEL)){
        if(!unsaved||save_note(dialog)||MessageBoxW(dialog,L"工作记录未保存，仍要退出吗？",L"Daydesk",
            MB_YESNO|MB_DEFBUTTON2|MB_ICONWARNING)==IDYES){KillTimer(dialog,1);desk(DESK_CLOSE,0,"");EndDialog(dialog,0);}
        return TRUE;
    }
    if(message==WM_TIMER&&w==1&&ready){check_date(dialog);return TRUE;}
    if(message!=WM_COMMAND||!ready)return FALSE;
    int id=LOWORD(w),code=HIWORD(w);
    if(id==IDOK){add_task(dialog);}
    else if(id==ID_NOTE&&code==EN_CHANGE){if(!loading_note)save_note(dialog);}
    else if(id==ID_VIEW&&code==CBN_SELCHANGE){
        int v=(int)SendDlgItemMessageW(dialog,ID_VIEW,CB_GETCURSEL,0,0);
        if(v>=0&&success(dialog,desk(DESK_VIEW,(size_t)v,""))){view=v;refresh(dialog,0);}
    }else if(id==ID_UNDO){
        if(success(dialog,desk(DESK_UNDO,0,"")))refresh(dialog,0);
    }else if(id==ID_TOGGLE||id==ID_REMOVE||id==ID_FOCUS||id==ID_EDIT||id==ID_MOVE||(id==ID_TASKS&&code==LBN_DBLCLK)){
        int i=(int)SendDlgItemMessageW(dialog,ID_TASKS,LB_GETCURSEL,0,0);
        if(i!=LB_ERR){
            if(id==ID_EDIT)edit_task(dialog,i);
            else if(id==ID_MOVE)move_task(dialog,i);
            else{int a=id==ID_REMOVE?DESK_REMOVE:id==ID_FOCUS?DESK_FOCUS:DESK_TOGGLE;if(success(dialog,desk(a,(size_t)i,"")))refresh(dialog,i);}
        }
    }else if(id==ID_PREV||id==ID_TODAY||id==ID_NEXT){
        if(!unsaved||save_note(dialog)){
            int direction=id==ID_PREV?0:id==ID_TODAY?1:2;
            const char *r=desk(DESK_DAY_SHIFT,(size_t)direction,"");
            if(success(dialog,r)){set_note(dialog,r+1);refresh(dialog,0);}
        }
    }else if(id==ID_REPORT){copy_report(dialog);}
    else if(id==ID_BACKUP){
        if(!unsaved||save_note(dialog)){const char *r=desk(DESK_BACKUP,0,"");if(success(dialog,r))label(dialog,ID_STATUS,r+1);}
    }else if(id==ID_RESTORE){
        if((!unsaved||save_note(dialog))&&MessageBoxW(dialog,L"恢复手动备份？当前数据会保存在上一次备份文件。",L"Daydesk",
            MB_YESNO|MB_DEFBUTTON2|MB_ICONWARNING)==IDYES){
            const char *r=desk(DESK_RESTORE,0,"");if(success(dialog,r)){set_note(dialog,r+1);refresh(dialog,0);SetDlgItemTextW(dialog,ID_STATUS,L"已恢复备份");}
        }
    }else return FALSE;
    return TRUE;
}
int WINAPI WinMain(HINSTANCE instance,HINSTANCE prev,LPSTR args,int show){
    SetProcessDPIAware();app_instance=instance;
    return (int)DialogBoxW(instance,MAKEINTRESOURCEW(ID_DESK),NULL,handler);
}
