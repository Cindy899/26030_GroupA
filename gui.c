/*
 * gui.c  -  GTK 3 window for the Moisture Rule Compiler
 * Student : Jarwin Worquie Monboe   ID: 26233   Group: A
 *
 * The window only reads the text boxes and shows results.
 * All the real work (parsing, AST, evaluation, code generation)
 * is done by the functions in ast.c.
 */
#include <gtk/gtk.h>
#include <string.h>
#include "ast.h"

typedef struct
{
    GtkWidget *rule_entry, *values_entry;
    GtkWidget *pre_entry, *in_entry, *post_entry, *stats_entry, *result_entry;
    GtkWidget *tree_view, *code_view;
    Node *root; /* tree that is currently compiled */
} App;

/* ---------- small helpers ---------- */
static void set_text_view(GtkWidget *tv, const char *text)
{
    gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(tv)), text, -1);
}

static GtkWidget *add_row(GtkWidget *grid, int row, const char *label, gboolean editable)
{
    GtkWidget *lab = gtk_label_new(label);
    gtk_widget_set_halign(lab, GTK_ALIGN_END);
    gtk_style_context_add_class(gtk_widget_get_style_context(lab), "rowlabel");
    gtk_grid_attach(GTK_GRID(grid), lab, 0, row, 1, 1);

    GtkWidget *e = gtk_entry_new();
    gtk_editable_set_editable(GTK_EDITABLE(e), editable);
    gtk_widget_set_hexpand(e, TRUE);
    gtk_grid_attach(GTK_GRID(grid), e, 1, row, 3, 1);
    return e;
}

static GtkWidget *add_panel(GtkWidget *box, const char *title, GtkWidget **view_out)
{
    GtkWidget *frame = gtk_frame_new(title);
    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    GtkWidget *tv = gtk_text_view_new();
    gtk_text_view_set_editable(GTK_TEXT_VIEW(tv), FALSE);
    gtk_text_view_set_monospace(GTK_TEXT_VIEW(tv), TRUE);
    gtk_text_view_set_left_margin(GTK_TEXT_VIEW(tv), 8);
    gtk_text_view_set_top_margin(GTK_TEXT_VIEW(tv), 6);
    gtk_container_add(GTK_CONTAINER(scroll), tv);
    gtk_container_add(GTK_CONTAINER(frame), scroll);
    gtk_widget_set_hexpand(frame, TRUE);
    gtk_widget_set_vexpand(frame, TRUE);
    gtk_box_pack_start(GTK_BOX(box), frame, TRUE, TRUE, 0);
    *view_out = tv;
    return frame;
}

static void clear_outputs(App *app)
{
    gtk_entry_set_text(GTK_ENTRY(app->pre_entry), "");
    gtk_entry_set_text(GTK_ENTRY(app->in_entry), "");
    gtk_entry_set_text(GTK_ENTRY(app->post_entry), "");
    gtk_entry_set_text(GTK_ENTRY(app->stats_entry), "");
    gtk_entry_set_text(GTK_ENTRY(app->result_entry), "");
    set_text_view(app->tree_view, "");
    set_text_view(app->code_view, "");
}

/* ---------- button: Compile AST ---------- */
static gboolean compile(App *app)
{
    char err[256];
    ast_destroy(app->root); /* free the old tree first */
    app->root = NULL;
    clear_outputs(app);

    const char *rule = gtk_entry_get_text(GTK_ENTRY(app->rule_entry));
    app->root = ast_parse(rule, err, sizeof err);
    if (!app->root)
    {
        char msg[300];
        snprintf(msg, sizeof msg, "ERROR: %s", err);
        gtk_entry_set_text(GTK_ENTRY(app->result_entry), msg);
        set_text_view(app->tree_view, "No tree built - fix the rule and compile again.");
        return FALSE;
    }

    StrBuf sb;
    sb_init(&sb);
    ast_preorder(app->root, &sb);
    gtk_entry_set_text(GTK_ENTRY(app->pre_entry), sb.data);
    sb.len = 0;
    sb.data[0] = '\0';
    ast_inorder(app->root, &sb);
    gtk_entry_set_text(GTK_ENTRY(app->in_entry), sb.data);
    sb.len = 0;
    sb.data[0] = '\0';
    ast_postorder(app->root, &sb);
    gtk_entry_set_text(GTK_ENTRY(app->post_entry), sb.data);

    char stats[80];
    snprintf(stats, sizeof stats, "Nodes = %d    Height = %d levels (%d edges)",
             ast_count_nodes(app->root), ast_height(app->root), ast_height(app->root) - 1);
    gtk_entry_set_text(GTK_ENTRY(app->stats_entry), stats);

    sb.len = 0;
    sb.data[0] = '\0';
    ast_print_tree(app->root, &sb);
    set_text_view(app->tree_view, sb.data);

    /* code is shown with the current values if they can be read */
    Env env;
    if (env_parse(gtk_entry_get_text(GTK_ENTRY(app->values_entry)), &env, err, sizeof err) != 0)
        env.count = 0;
    sb.len = 0;
    sb.data[0] = '\0';
    ast_gen_tac(app->root, &env, &sb);
    sb_printf(&sb, "\n");
    ast_gen_vm(app->root, &env, &sb);
    set_text_view(app->code_view, sb.data);
    sb_free(&sb);

    gtk_entry_set_text(GTK_ENTRY(app->result_entry), "Compiled OK - press Evaluate");
    return TRUE;
}

static void on_compile(GtkButton *b, gpointer data)
{
    (void)b;
    compile((App *)data);
}

/* ---------- button: Evaluate ---------- */
static void on_evaluate(GtkButton *b, gpointer data)
{
    (void)b;
    App *app = data;
    if (!compile(app))
        return; /* always evaluate the rule that is on screen */

    char err[256], msg[320];
    Env env;
    int result, vm_result;

    if (env_parse(gtk_entry_get_text(GTK_ENTRY(app->values_entry)), &env, err, sizeof err) != 0 ||
        ast_evaluate(app->root, &env, &result, err, sizeof err) != 0)
    {
        snprintf(msg, sizeof msg, "ERROR: %s", err);
        gtk_entry_set_text(GTK_ENTRY(app->result_entry), msg);
        return;
    }
    int vm_ok = ast_run_vm(app->root, &env, &vm_result, err, sizeof err) == 0;
    snprintf(msg, sizeof msg, "%d (%s)  ->  irrigation %s     [stack VM: %d %s]",
             result, result ? "TRUE" : "FALSE", result ? "NEEDED" : "NOT needed",
             vm_ok ? vm_result : -1, (vm_ok && vm_result == result) ? "match" : "check");
    gtk_entry_set_text(GTK_ENTRY(app->result_entry), msg);
}

/* ---------- button: Clear ---------- */
static void on_clear(GtkButton *b, gpointer data)
{
    (void)b;
    App *app = data;
    ast_destroy(app->root);
    app->root = NULL;
    gtk_entry_set_text(GTK_ENTRY(app->rule_entry), "");
    gtk_entry_set_text(GTK_ENTRY(app->values_entry), "");
    clear_outputs(app);
}

static void on_destroy(GtkWidget *w, gpointer data)
{
    (void)w;
    App *app = data;
    ast_destroy(app->root); /* no leaks when the window closes */
    app->root = NULL;
    gtk_main_quit();
}

int main(int argc, char **argv)
{
    gtk_init(&argc, &argv);
    static App app;

    GtkCssProvider *css = gtk_css_provider_new();
    gtk_css_provider_load_from_data(css,
                                    ".title { font-weight: bold; padding: 6px; background: #e3e6ea; }"
                                    ".rowlabel { padding: 0 10px; }",
                                    -1, NULL);
    gtk_style_context_add_provider_for_screen(gdk_screen_get_default(),
                                              GTK_STYLE_PROVIDER(css), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);

    GtkWidget *win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(win),
                         "Moisture Rule Compiler (Binary Tree AST) - Jarwin W. Monboe | 26233 | Group A");
    gtk_window_set_default_size(GTK_WINDOW(win), 1000, 760);
    g_signal_connect(win, "destroy", G_CALLBACK(on_destroy), &app);

    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_container_set_border_width(GTK_CONTAINER(vbox), 10);
    gtk_container_add(GTK_CONTAINER(win), vbox);

    GtkWidget *title = gtk_label_new("Moisture Rule Compiler (Binary Tree AST)");
    gtk_style_context_add_class(gtk_widget_get_style_context(title), "title");
    gtk_box_pack_start(GTK_BOX(vbox), title, FALSE, FALSE, 0);

    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 6);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 8);
    gtk_grid_set_column_homogeneous(GTK_GRID(grid), FALSE);
    gtk_box_pack_start(GTK_BOX(vbox), grid, FALSE, FALSE, 0);

    app.rule_entry = add_row(grid, 0, "Moisture Rule:", TRUE);
    app.values_entry = add_row(grid, 1, "Values (opt):", TRUE);

    GtkWidget *bc = gtk_button_new_with_label("Compile AST");
    GtkWidget *be = gtk_button_new_with_label("Evaluate");
    GtkWidget *bx = gtk_button_new_with_label("Clear");
    GtkWidget *bbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_box_set_homogeneous(GTK_BOX(bbox), TRUE); /* equal-width buttons */
    gtk_box_pack_start(GTK_BOX(bbox), bc, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(bbox), be, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(bbox), bx, TRUE, TRUE, 0);
    gtk_grid_attach(GTK_GRID(grid), bbox, 1, 2, 3, 1);
    g_signal_connect(bc, "clicked", G_CALLBACK(on_compile), &app);
    g_signal_connect(be, "clicked", G_CALLBACK(on_evaluate), &app);
    g_signal_connect(bx, "clicked", G_CALLBACK(on_clear), &app);

    app.pre_entry = add_row(grid, 3, "Pre-order:", FALSE);
    app.in_entry = add_row(grid, 4, "In-order:", FALSE);
    app.post_entry = add_row(grid, 5, "Post-order:", FALSE);
    app.stats_entry = add_row(grid, 6, "Nodes / Height:", FALSE);
    app.result_entry = add_row(grid, 7, "Result:", FALSE);

    GtkWidget *hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_box_set_homogeneous(GTK_BOX(hbox), TRUE);
    gtk_box_pack_start(GTK_BOX(vbox), hbox, TRUE, TRUE, 0);
    add_panel(hbox, "Moisture AST Binary Tree", &app.tree_view);
    add_panel(hbox, "TAC / Stack VM Output", &app.code_view);

    /* start with the assignment rule and values filled in */
    gtk_entry_set_text(GTK_ENTRY(app.rule_entry), "(moisture < 35 || dry_soil == 1) && !soil_wet");
    gtk_entry_set_text(GTK_ENTRY(app.values_entry), "moisture=32, dry_soil=0, soil_wet=0");

    gtk_widget_show_all(win);
    gtk_main();
    return 0;
}
