#include <gtk/gtk.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include "../Desk.h"

static GtkWidget *window, *entry, *rows, *summary, *status, *filter, *undo_button;
static GtkWidget *day_label, *today_label, *next_button, *today_button, *focus_button;
static GtkTextBuffer *notes;
static gchar *today;
static gboolean unsaved, loading_note;
static int view;

static void refresh(void);
static gboolean flush_note(void);

static gboolean error_dialog(const char *reply) {
    if (reply && *reply == '=') return TRUE;
    GtkWidget *dialog=gtk_message_dialog_new(GTK_WINDOW(window),GTK_DIALOG_MODAL,
        GTK_MESSAGE_ERROR,GTK_BUTTONS_CLOSE,"%s",reply?reply+1:"操作失败");
    gtk_dialog_run(GTK_DIALOG(dialog)); gtk_widget_destroy(dialog);
    return FALSE;
}
static void set_note(const char *text) {
    loading_note=TRUE;
    gtk_text_buffer_set_text(notes,text,-1);
    loading_note=FALSE;
    unsaved=FALSE;
    gtk_label_set_text(GTK_LABEL(status),"已保存到本机");
}
static gboolean flush_note(void) {
    GtkTextIter start,end;
    gtk_text_buffer_get_bounds(notes,&start,&end);
    gchar *text=gtk_text_buffer_get_text(notes,&start,&end,FALSE);
    const char *r=desk(DESK_NOTE,0,text);
    unsaved=*r=='!';
    gtk_label_set_text(GTK_LABEL(status),unsaved?r+1:"已自动保存");
    g_free(text);
    return !unsaved;
}
static void save_note(GtkTextBuffer *unused,gpointer data) {
    if (!loading_note) flush_note();
}
static gchar *local_date(void) {
    GDateTime *time=g_date_time_new_now_local();
    gchar *date=g_date_time_format(time,"%Y-%m-%d");
    g_date_time_unref(time); return date;
}
static gboolean update_date(gpointer unused) {
    gchar *date=local_date();
    if (g_strcmp0(date,today)!=0 && (!unsaved || flush_note())) {
        const char *r=desk(DESK_TODAY,0,date);
        if (error_dialog(r)) {
            g_free(today); today=g_strdup(date);
            set_note(r+1); refresh();
        }
    }
    g_free(date);
    return G_SOURCE_CONTINUE;
}
static int selected(void) {
    GtkListBoxRow *r=gtk_list_box_get_selected_row(GTK_LIST_BOX(rows));
    return r?gtk_list_box_row_get_index(r):-1;
}
static void change(int action,size_t index,const char *value) {
    if(error_dialog(desk(action,index,value))) refresh();
}
static void add_task(GtkWidget *sender,gpointer data) {
    const char *title=gtk_entry_get_text(GTK_ENTRY(entry));
    if (!*title) return;
    if (error_dialog(desk(DESK_ADD,0,title))) {
        gtk_entry_set_text(GTK_ENTRY(entry),"");
        if (view==3) gtk_combo_box_set_active(GTK_COMBO_BOX(filter),0);
        else refresh();
        gtk_widget_grab_focus(entry);
    }
}
static void toggle(GtkButton *button,gpointer index) {
    change(DESK_TOGGLE,GPOINTER_TO_SIZE(index),"");
}
static void row_action(GtkButton *button,gpointer action) {
    int i=selected(); if(i<0)return;
    change(GPOINTER_TO_INT(action),(size_t)i,"");
}
static void edit_task(GtkButton *button,gpointer unused) {
    int i=selected(); if(i<0)return;
    const char *r=desk(DESK_TITLE,(size_t)i,"");
    if (!error_dialog(r)) return;
    GtkWidget *dialog=gtk_dialog_new_with_buttons("编辑任务",GTK_WINDOW(window),GTK_DIALOG_MODAL,
        "取消",GTK_RESPONSE_CANCEL,"保存",GTK_RESPONSE_ACCEPT,NULL);
    GtkWidget *input=gtk_entry_new();
    gtk_entry_set_text(GTK_ENTRY(input),r+1);
    gtk_entry_set_activates_default(GTK_ENTRY(input),TRUE);
    gtk_dialog_set_default_response(GTK_DIALOG(dialog),GTK_RESPONSE_ACCEPT);
    GtkWidget *area=gtk_dialog_get_content_area(GTK_DIALOG(dialog));
    gtk_container_set_border_width(GTK_CONTAINER(area),12);
    gtk_box_pack_start(GTK_BOX(area),input,TRUE,TRUE,0);
    gtk_widget_show_all(dialog);
    if(gtk_dialog_run(GTK_DIALOG(dialog))==GTK_RESPONSE_ACCEPT)
        change(DESK_EDIT,(size_t)i,gtk_entry_get_text(GTK_ENTRY(input)));
    gtk_widget_destroy(dialog);
}
static void move_task(GtkButton *button,gpointer data) {
    int i=selected(); if(i<0)return;
    GtkWidget *dialog=gtk_dialog_new_with_buttons("移动任务",GTK_WINDOW(window),GTK_DIALOG_MODAL,
        "取消",GTK_RESPONSE_CANCEL,"今天",10,"本周",11,"以后",12,NULL);
    int r=gtk_dialog_run(GTK_DIALOG(dialog));
    gtk_widget_destroy(dialog);
    if(r>=10 && r<=12) {char v[2]={(char)('0'+r-10),0};change(DESK_MOVE,(size_t)i,v);}
}
static void undo(GtkButton *button,gpointer unused) { change(DESK_UNDO,0,""); }
static void view_changed(GtkComboBox *box,gpointer unused) {
    int n=gtk_combo_box_get_active(box);
    if(n<0)return;
    if(error_dialog(desk(DESK_VIEW,(size_t)n,""))) { view=n; refresh(); }
}
static void refresh(void) {
    int previous=selected();
    GList *children=gtk_container_get_children(GTK_CONTAINER(rows));
    for(GList *child=children;child;child=child->next)gtk_widget_destroy(child->data);
    g_list_free(children);
    size_t count=g_ascii_strtoull(desk(DESK_COUNT,0,"")+1,NULL,10);
    for(size_t i=0;i<count;i++) {
        const char *r=desk(DESK_ITEM,i,"");
        if(*r!='=' || strlen(r)<4)continue;
        gboolean done=r[1]=='+', focus=r[2]=='*';
        gchar *title=g_strdup_printf("%s%s",focus?"★  ":"",r+4);
        GtkWidget *row=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,8);
        GtkWidget *check=gtk_check_button_new();
        GtkWidget *label=gtk_label_new(title);
        g_free(title);
        gtk_label_set_xalign(GTK_LABEL(label),0);
        gtk_label_set_line_wrap(GTK_LABEL(label),TRUE);
        gtk_label_set_line_wrap_mode(GTK_LABEL(label),PANGO_WRAP_WORD_CHAR);
        if(done){PangoAttrList *attrs=pango_attr_list_new();pango_attr_list_insert(attrs,pango_attr_strikethrough_new(TRUE));gtk_label_set_attributes(GTK_LABEL(label),attrs);pango_attr_list_unref(attrs);}
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(check),done);
        g_signal_connect(check,"clicked",G_CALLBACK(toggle),GSIZE_TO_POINTER(i));
        gtk_box_pack_start(GTK_BOX(row),check,FALSE,FALSE,0);
        gtk_box_pack_start(GTK_BOX(row),label,TRUE,TRUE,0);
        gtk_widget_set_margin_start(row,5);gtk_widget_set_margin_end(row,5);
        gtk_widget_set_margin_top(row,6);gtk_widget_set_margin_bottom(row,6);
        gtk_list_box_insert(GTK_LIST_BOX(rows),row,-1);
    }
    if(count) {
        int i=previous<0?0:previous;
        if((size_t)i>=count)i=(int)count-1;
        gtk_list_box_select_row(GTK_LIST_BOX(rows),gtk_list_box_get_row_at_index(GTK_LIST_BOX(rows),i));
    }
    gtk_label_set_text(GTK_LABEL(summary),desk(DESK_SUMMARY,0,"")+1);
    gtk_widget_set_sensitive(undo_button,strcmp(desk(DESK_CAN_UNDO,0,"")+1,"1")==0);
    gtk_widget_set_sensitive(focus_button,view==0);
    gchar *day=g_strdup(desk(DESK_DAY_LABEL,0,"")+1);
    gtk_label_set_text(GTK_LABEL(day_label),day);
    gtk_label_set_text(GTK_LABEL(today_label),today);
    gtk_widget_set_sensitive(next_button,g_strcmp0(day,today)<0);
    gtk_widget_set_sensitive(today_button,g_strcmp0(day,today)!=0);
    g_free(day);gtk_widget_show_all(rows);
}
static void shift(GtkButton *button,gpointer direction) {
    if(unsaved && !flush_note())return;
    const char *r=desk(DESK_DAY_SHIFT,(size_t)GPOINTER_TO_INT(direction),"");
    if(error_dialog(r)){set_note(r+1);refresh();}
}
static void copy_report(GtkButton *button,gpointer unused) {
    if(unsaved && !flush_note())return;
    const char *r=desk(DESK_REPORT,0,"");
    if(error_dialog(r)){
        GtkClipboard *clip=gtk_clipboard_get(GDK_SELECTION_CLIPBOARD);
        gtk_clipboard_set_text(clip,r+1,-1);
        gtk_clipboard_store(clip);
        gtk_label_set_text(GTK_LABEL(status),"已复制 Markdown 工作总结");
    }
}
static void backup(GtkButton *button,gpointer unused) {
    if(unsaved && !flush_note())return;
    const char *r=desk(DESK_BACKUP,0,"");
    if(error_dialog(r))gtk_label_set_text(GTK_LABEL(status),r+1);
}
static void restore(GtkButton *button,gpointer unused) {
    if(unsaved && !flush_note())return;
    GtkWidget *d=gtk_message_dialog_new(GTK_WINDOW(window),GTK_DIALOG_MODAL,GTK_MESSAGE_WARNING,
        GTK_BUTTONS_YES_NO,"恢复手动备份？当前数据会保存到上一次备份文件。");
    int response=gtk_dialog_run(GTK_DIALOG(d));gtk_widget_destroy(d);
    if(response==GTK_RESPONSE_YES) {
        const char *r=desk(DESK_RESTORE,0,"");
        if(error_dialog(r)){set_note(r+1);refresh();gtk_label_set_text(GTK_LABEL(status),"已恢复备份");}
    }
}
static gboolean closing(GtkWidget *widget,GdkEvent *event,gpointer data) {
    if(!unsaved || flush_note())return FALSE;
    GtkWidget *d=gtk_message_dialog_new(GTK_WINDOW(window),GTK_DIALOG_MODAL,GTK_MESSAGE_WARNING,
        GTK_BUTTONS_YES_NO,"工作记录未保存，仍要退出吗？");
    int r=gtk_dialog_run(GTK_DIALOG(d));gtk_widget_destroy(d);
    return r!=GTK_RESPONSE_YES;
}
static void destroy(GtkWidget *w,gpointer data) {desk(DESK_CLOSE,0,"");gtk_main_quit();}
static void scroll(GtkWidget *box,GtkWidget *child) {
    GtkWidget *pane=gtk_scrolled_window_new(NULL,NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(pane),GTK_POLICY_NEVER,GTK_POLICY_AUTOMATIC);
    gtk_container_add(GTK_CONTAINER(pane),child);
    gtk_box_pack_start(GTK_BOX(box),pane,TRUE,TRUE,0);
}
static GtkWidget *button(GtkWidget *box,const char *text,GCallback cb,gpointer value) {
    GtkWidget *b=gtk_button_new_with_label(text);g_signal_connect(b,"clicked",cb,value);
    gtk_box_pack_start(GTK_BOX(box),b,FALSE,FALSE,0);return b;
}
static GtkWidget *heading(const char *text) {
    GtkWidget *l=gtk_label_new(NULL);gtk_label_set_markup(GTK_LABEL(l),text);
    gtk_label_set_xalign(GTK_LABEL(l),0);return l;
}
int main(int argc,char **argv) {
    gtk_init(&argc,&argv);
    gchar *dir=g_build_filename(g_get_user_data_dir(),"Daydesk",NULL);
    gchar *path=g_build_filename(dir,"board.txt",NULL);
    const char *r=g_mkdir_with_parents(dir,0700)?NULL:desk(DESK_LOAD,0,path);
    if(!r||*r=='!'){
        GtkWidget *d=gtk_message_dialog_new(NULL,GTK_DIALOG_MODAL,GTK_MESSAGE_ERROR,GTK_BUTTONS_CLOSE,
            "%s",r?r+1:g_strerror(errno));gtk_dialog_run(GTK_DIALOG(d));return 1;
    }
    g_free(dir);g_free(path);
    today=local_date();
    r=desk(DESK_TODAY,0,today);
    if(!error_dialog(r))return 1;
    gchar *initial=g_strdup(r+1);
    window=gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(window),"Daydesk · 把今天做好");
    gtk_window_set_default_size(GTK_WINDOW(window),940,600);
    gtk_widget_set_size_request(window,720,420);
    gtk_container_set_border_width(GTK_CONTAINER(window),18);
    g_signal_connect(window,"destroy",G_CALLBACK(destroy),NULL);
    g_signal_connect(window,"delete-event",G_CALLBACK(closing),NULL);
    GtkWidget *root=gtk_box_new(GTK_ORIENTATION_VERTICAL,12);gtk_container_add(GTK_CONTAINER(window),root);
    GtkWidget *header=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,8);
    gtk_box_pack_start(GTK_BOX(root),header,FALSE,FALSE,0);
    gtk_box_pack_start(GTK_BOX(header),heading("<big><b>Daydesk</b></big>  ·  把今天做好"),TRUE,TRUE,0);
    today_label=gtk_label_new(today);gtk_box_pack_start(GTK_BOX(header),today_label,FALSE,FALSE,0);
    button(header,"备份",G_CALLBACK(backup),NULL);button(header,"恢复",G_CALLBACK(restore),NULL);
    GtkWidget *strip=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,8);
    gtk_box_pack_start(GTK_BOX(root),strip,FALSE,FALSE,0);
    summary=gtk_label_new("");gtk_label_set_xalign(GTK_LABEL(summary),0);
    gtk_box_pack_start(GTK_BOX(strip),summary,TRUE,TRUE,0);
    undo_button=button(strip,"撤销删除",G_CALLBACK(undo),NULL);

    GtkWidget *columns=gtk_paned_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_box_pack_start(GTK_BOX(root),columns,TRUE,TRUE,0);
    GtkWidget *left=gtk_box_new(GTK_ORIENTATION_VERTICAL,8);
    GtkWidget *right=gtk_box_new(GTK_ORIENTATION_VERTICAL,8);
    gtk_paned_pack1(GTK_PANED(columns),left,TRUE,FALSE);gtk_paned_pack2(GTK_PANED(columns),right,TRUE,FALSE);
    gtk_paned_set_position(GTK_PANED(columns),505);
    gtk_box_pack_start(GTK_BOX(left),heading("<b>待办清单</b>"),FALSE,FALSE,0);
    filter=gtk_combo_box_text_new();
    const char *labels[]={"今天","本周","以后","已完成"};
    for(int i=0;i<4;i++)gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(filter),labels[i]);
    gtk_combo_box_set_active(GTK_COMBO_BOX(filter),0);
    gtk_box_pack_start(GTK_BOX(left),filter,FALSE,FALSE,0);
    GtkWidget *input=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,6);
    entry=gtk_entry_new();gtk_entry_set_placeholder_text(GTK_ENTRY(entry),"输入任务，回车添加");
    g_signal_connect(entry,"activate",G_CALLBACK(add_task),NULL);
    gtk_box_pack_start(GTK_BOX(input),entry,TRUE,TRUE,0);
    button(input,"添加",G_CALLBACK(add_task),NULL);
    gtk_box_pack_start(GTK_BOX(left),input,FALSE,FALSE,0);
    rows=gtk_list_box_new();gtk_list_box_set_selection_mode(GTK_LIST_BOX(rows),GTK_SELECTION_SINGLE);
    GtkWidget *empty=gtk_label_new("暂无任务");gtk_widget_show(empty);gtk_list_box_set_placeholder(GTK_LIST_BOX(rows),empty);
    scroll(left,rows);
    GtkWidget *tools=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,6);
    gtk_box_pack_start(GTK_BOX(left),tools,FALSE,FALSE,0);
    focus_button=button(tools,"★ 重点",G_CALLBACK(row_action),GINT_TO_POINTER(DESK_FOCUS));
    button(tools,"编辑",G_CALLBACK(edit_task),NULL);button(tools,"移动",G_CALLBACK(move_task),NULL);
    button(tools,"删除",G_CALLBACK(row_action),GINT_TO_POINTER(DESK_REMOVE));

    gtk_box_pack_start(GTK_BOX(right),heading("<b>工作记录</b>"),FALSE,FALSE,0);
    GtkWidget *daybar=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,6);
    button(daybar,"‹",G_CALLBACK(shift),GINT_TO_POINTER(0));
    day_label=gtk_label_new(today);gtk_box_pack_start(GTK_BOX(daybar),day_label,TRUE,TRUE,0);
    today_button=button(daybar,"今天",G_CALLBACK(shift),GINT_TO_POINTER(1));
    next_button=button(daybar,"›",G_CALLBACK(shift),GINT_TO_POINTER(2));
    gtk_box_pack_start(GTK_BOX(right),daybar,FALSE,FALSE,0);
    GtkWidget *note=gtk_text_view_new();gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(note),GTK_WRAP_WORD_CHAR);
    gtk_text_view_set_left_margin(GTK_TEXT_VIEW(note),10);gtk_text_view_set_right_margin(GTK_TEXT_VIEW(note),10);
    notes=gtk_text_view_get_buffer(GTK_TEXT_VIEW(note));
    scroll(right,note);
    status=gtk_label_new("数据仅保存在本机");gtk_label_set_line_wrap(GTK_LABEL(status),TRUE);
    gtk_widget_set_tooltip_text(note,"进展、问题、解决方法、下一步");
    button(right,"复制工作总结 · Markdown",G_CALLBACK(copy_report),NULL);
    gtk_box_pack_end(GTK_BOX(right),status,FALSE,FALSE,0);
    set_note(initial);g_free(initial);
    g_signal_connect(notes,"changed",G_CALLBACK(save_note),NULL);
    g_signal_connect(filter,"changed",G_CALLBACK(view_changed),NULL);
    refresh();gtk_widget_show_all(window);gtk_widget_grab_focus(entry);
    g_timeout_add_seconds(60,update_date,NULL);
    gtk_main();g_free(today);
    return 0;
}
