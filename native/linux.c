#include <gtk/gtk.h>
#include <errno.h>
#include "../Desk.h"

static GtkWidget *window, *entry, *rows, *progress, *status;
static gboolean unsaved;

static void refresh(void);

static void change_task(int action, size_t index, const char *title) {
    const char *reply = desk(action, index, title);
    if (*reply == '!') {
        GtkWidget *dialog = gtk_message_dialog_new(GTK_WINDOW(window), GTK_DIALOG_MODAL,
            GTK_MESSAGE_ERROR, GTK_BUTTONS_CLOSE, "%s", reply + 1);
        gtk_dialog_run(GTK_DIALOG(dialog));
        gtk_widget_destroy(dialog);
    } else if (action == DESK_ADD) {
        gtk_entry_set_text(GTK_ENTRY(entry), "");
        gtk_widget_grab_focus(entry);
    }
    refresh();
}

static void add_task(GtkWidget *sender, gpointer data) {
    const char *title = gtk_entry_get_text(GTK_ENTRY(entry));
    if (*title) change_task(DESK_ADD, 0, title);
}

static void toggle(GtkButton *button, gpointer index) {
    change_task(DESK_TOGGLE, GPOINTER_TO_SIZE(index), "");
}

static void remove_task(GtkButton *button, gpointer index) {
    change_task(DESK_REMOVE, GPOINTER_TO_SIZE(index), "");
}

static void refresh(void) {
    GList *children = gtk_container_get_children(GTK_CONTAINER(rows));
    for (GList *child = children; child; child = child->next)
        gtk_widget_destroy(child->data);
    g_list_free(children);
    size_t count = g_ascii_strtoull(desk(DESK_COUNT, 0, "") + 1, NULL, 10);
    size_t done = 0;
    for (size_t i = 0; i < count; i++) {
        const char *item = desk(DESK_ITEM, i, "") + 1;
        gboolean checked = *item == '+';
        done += checked;
        GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        GtkWidget *check = gtk_check_button_new_with_label(item + 1);
        GtkLabel *label = GTK_LABEL(gtk_bin_get_child(GTK_BIN(check)));
        gtk_label_set_ellipsize(label, PANGO_ELLIPSIZE_END);
        gtk_widget_set_tooltip_text(check, item + 1);
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(check), checked);
        GtkWidget *del = gtk_button_new_with_label("删除");
        g_signal_connect(check, "clicked", G_CALLBACK(toggle), GSIZE_TO_POINTER(i));
        g_signal_connect(del, "clicked", G_CALLBACK(remove_task), GSIZE_TO_POINTER(i));
        gtk_box_pack_start(GTK_BOX(row), check, TRUE, TRUE, 0);
        gtk_box_pack_end(GTK_BOX(row), del, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(rows), row, FALSE, FALSE, 0);
    }
    char text[96];
    g_snprintf(text, sizeof text, "已完成  %zu / %zu", done, count);
    gtk_progress_bar_set_text(GTK_PROGRESS_BAR(progress), text);
    gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(progress), count ? (double)done/count : 0);
    gtk_widget_show_all(rows);
}

static void save_note(GtkTextBuffer *buffer, gpointer data) {
    GtkTextIter start, end;
    gtk_text_buffer_get_bounds(buffer, &start, &end);
    gchar *text = gtk_text_buffer_get_text(buffer, &start, &end, FALSE);
    const char *reply = desk(DESK_NOTE, 0, text);
    unsaved = *reply == '!';
    gtk_label_set_text(GTK_LABEL(status), unsaved ? reply + 1 : "已保存到本机");
    g_free(text);
}

static gboolean closing(GtkWidget *widget, GdkEvent *event, gpointer data) {
    if (!unsaved) return FALSE;
    GtkWidget *dialog = gtk_message_dialog_new(GTK_WINDOW(window), GTK_DIALOG_MODAL,
        GTK_MESSAGE_WARNING, GTK_BUTTONS_YES_NO, "随手记未保存，仍要退出吗？");
    int response = gtk_dialog_run(GTK_DIALOG(dialog));
    gtk_widget_destroy(dialog);
    return response != GTK_RESPONSE_YES;
}

static void scroll(GtkWidget *box, GtkWidget *child) {
    GtkWidget *pane = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(pane), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_container_add(GTK_CONTAINER(pane), child);
    gtk_box_pack_start(GTK_BOX(box), pane, TRUE, TRUE, 0);
}

int main(int argc, char **argv) {
    gtk_init(&argc, &argv);
    gchar *dir = g_build_filename(g_get_user_data_dir(), "Daydesk", NULL);
    gchar *path = g_build_filename(dir, "board.txt", NULL);
    const char *reply = g_mkdir_with_parents(dir, 0700) ? NULL : desk(DESK_LOAD, 0, path);
    if (!reply || *reply == '!') {
        GtkWidget *dialog = gtk_message_dialog_new(NULL, GTK_DIALOG_MODAL, GTK_MESSAGE_ERROR,
            GTK_BUTTONS_CLOSE, "%s", reply ? reply + 1 : g_strerror(errno));
        gtk_dialog_run(GTK_DIALOG(dialog));
        return 1;
    }
    g_free(dir);
    g_free(path);
    window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(window), "Daydesk");
    gtk_window_set_default_size(GTK_WINDOW(window), 820, 520);
    gtk_widget_set_size_request(window, 600, 360);
    gtk_container_set_border_width(GTK_CONTAINER(window), 20);
    g_signal_connect(window, "destroy", G_CALLBACK(gtk_main_quit), NULL);
    g_signal_connect(window, "delete-event", G_CALLBACK(closing), NULL);
    GtkWidget *columns = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 20);
    gtk_box_set_homogeneous(GTK_BOX(columns), TRUE);
    gtk_container_add(GTK_CONTAINER(window), columns);
    GtkWidget *left = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    GtkWidget *right = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_container_add(GTK_CONTAINER(columns), left);
    gtk_container_add(GTK_CONTAINER(columns), right);
    gtk_box_pack_start(GTK_BOX(left), gtk_label_new("待办"), FALSE, FALSE, 0);
    progress = gtk_progress_bar_new();
    gtk_progress_bar_set_show_text(GTK_PROGRESS_BAR(progress), TRUE);
    gtk_box_pack_start(GTK_BOX(left), progress, FALSE, FALSE, 0);
    GtkWidget *input = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(entry), "添加待办，回车确认");
    GtkWidget *add = gtk_button_new_with_label("添加");
    g_signal_connect(entry, "activate", G_CALLBACK(add_task), NULL);
    g_signal_connect(add, "clicked", G_CALLBACK(add_task), NULL);
    gtk_box_pack_start(GTK_BOX(input), entry, TRUE, TRUE, 0);
    gtk_container_add(GTK_CONTAINER(input), add);
    gtk_box_pack_start(GTK_BOX(left), input, FALSE, FALSE, 0);
    rows = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    scroll(left, rows);
    gtk_box_pack_start(GTK_BOX(right), gtk_label_new("随手记"), FALSE, FALSE, 0);
    GtkWidget *notes = gtk_text_view_new();
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(notes), GTK_WRAP_WORD_CHAR);
    GtkTextBuffer *buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(notes));
    gtk_text_buffer_set_text(buffer, reply + 1, -1);
    g_signal_connect(buffer, "changed", G_CALLBACK(save_note), NULL);
    scroll(right, notes);
    status = gtk_label_new("已保存到本机");
    gtk_label_set_line_wrap(GTK_LABEL(status), TRUE);
    gtk_box_pack_end(GTK_BOX(right), status, FALSE, FALSE, 0);
    refresh();
    gtk_widget_show_all(window);
    gtk_main();
    return 0;
}
