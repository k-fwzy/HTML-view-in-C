#include <gtk/gtk.h>
#include <webkit2/webkit2.h>
#include <gio/gio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <stdio.h>

//typedeffing gtk widgets for better readability
typedef GtkWidget GTKwindow_t;
typedef GtkWidget GTKbutton_t;
typedef GtkWidget GTKbox_t;
typedef GtkWidget GTKtext_box_t;
typedef GtkWidget GTKweb_view_t;

//modes for file watching
enum watchMode {
    WATCH_DISABLED = 0,
    WATCH_HYBRID,
    WATCH_POLL,
    WATCH_MONITOR
};

//file watching configuration struct
typedef struct {
    enum watchMode mode;
    const char* file_path;
    int poll_interval_ms;
    bool fallback_on_error;
}fileWatchConfig;

//gtk global variables
static GTKwindow_t* glbl_win = NULL;
static GTKbox_t* glbl_box = NULL;
static GTKweb_view_t* glbl_gtk_wv = NULL;
static GTKtext_box_t* glbl_url_entry = NULL;

//webkit global variables
static WebKitWebView* glbl_wk_wv = NULL;

//file watching global variables
static GFileMonitor* glbl_file_monitor = NULL;
static gboolean glbl_is_watching = FALSE;
static guint glbl_poll_timer = 0;

//content manager global variables
static WebKitUserContentManager* glbl_content_manager = NULL;

//global console window variables
static GTKbox_t* glbl_console_window = NULL;
static GTKtext_box_t* glbl_console_text = NULL;
static GTKbutton_t* glbl_console_button = NULL;
static gboolean glbl_console_visible = FALSE;

//config global variables
static const char DEFAULT_HTML_FILE[] = "pages/index.html";
static fileWatchConfig glbl_config = {
    .mode = WATCH_HYBRID,
    .file_path = DEFAULT_HTML_FILE,
    .poll_interval_ms = 200,
    .fallback_on_error = true
};

// Forward declarations
static void cb_onConsoleMessage(
    WebKitUserContentManager* manager, 
    WebKitJavascriptResult* js_result, 
    gpointer user_data
);

//core web view functions
GTKweb_view_t* WVinit(void);
void WVloadHTMLfile(void);
void WVloadHTMLurl(const char* url);
void WVreloadHTML(void);
char* WVgetCurrentURL(void);

//window functions
GTKwindow_t* windowInit(const char* title, int width, int height);
GTKbox_t* newVerticalBoxArea(int spacing);
GTKbox_t* newHorizontalBoxArea(int spacing);
void windowDisplay(void);

//ui components
GTKtext_box_t* appendTextBox(const char* placeholder, void(*cb)(GtkEntry*, gpointer), gpointer ud);
GTKbutton_t* appendButton(const char* label, void(*cb)(GtkButton*, gpointer), gpointer ud);
void cb_urlOnEnter(GtkEntry* entry, gpointer user_data);
void cb_urlOnFetch(GtkButton* button, gpointer user_data);
void cb_urlOnRefresh(GtkButton* button, gpointer user_data);
void cb_urlOnUpdate(WebKitLoadEvent load_event, gpointer user_data);

//file watching functions
void fileWatchSetConfig(fileWatchConfig config);
void fileWatchStart(void);
void fileWatchStop(void);
void fileWatchCleanup(void);
static void cb_onFileChange(
    GFileMonitor* monitor, 
    GFile* file, 
    GFile* other_file,
    GFileMonitorEvent event_type, 
    gpointer user_data
);
static gboolean cb_onPollTimer(gpointer user_data);

//===== entry point
int 
main(int argc, char** argv){
    gtk_init(&argc, &argv);

    glbl_win = windowInit("HTML Viewer", 900, 700);
    if(!glbl_win) return 1;

    glbl_box = newVerticalBoxArea(5);
    if(!glbl_box) return 1;

    glbl_url_entry = appendTextBox("enter URL", cb_urlOnEnter, NULL);
    if(!glbl_url_entry) return 1;

    glbl_gtk_wv = WVinit();
    if(!glbl_gtk_wv) return 1;

    GTKbutton_t* refresh_btn = appendButton("refresh", cb_urlOnRefresh, NULL);
    if(!refresh_btn) return 1;

    GTKbutton_t* fetch_btn = appendButton("fetch", cb_urlOnFetch, glbl_url_entry);
    if(!fetch_btn) return 1;

    g_signal_connect(glbl_wk_wv, "load-changed", G_CALLBACK(cb_urlOnUpdate), NULL);
    fileWatchStart();

    windowDisplay();
    fileWatchCleanup();
    return 0;
}

//initialize the main app window
GTKwindow_t* 
windowInit(const char* title, int width, int height){
    if(!title || width <= 0 || height <= 0) return NULL;

    GTKwindow_t* new = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    if(!new) return NULL;

    gtk_window_set_title(GTK_WINDOW(new), title);
    gtk_window_set_default_size(GTK_WINDOW(new), width, height);
    g_signal_connect(new, "destroy", G_CALLBACK(gtk_main_quit), NULL);

    return new;
}

//create a vertical box container
GTKbox_t* 
newVerticalBoxArea(int spacing){
    GTKbox_t* new = gtk_box_new(GTK_ORIENTATION_VERTICAL, spacing);
    return new;
}

//create a horizontal box container
GTKbox_t*
newHorizontalBoxArea(int spacing){
    GTKbox_t* new = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, spacing);
    return new;
}

//add all widgets to the window and start the gtk main loop
void 
windowDisplay(void){
    if(!glbl_win || !glbl_box){
        g_printerr("[ERR] windowDisplay: window or box not initialized");
        return;
    }

    gtk_container_add(GTK_CONTAINER(glbl_win), glbl_box);
    gtk_widget_show_all(glbl_win);
    gtk_main();
}

//add a button to the main window
GTKbutton_t* 
appendButton(const char* label, void(*cb)(GtkButton*, gpointer), gpointer ud){
    GTKbutton_t* new = gtk_button_new_with_label(label);
    if(!new) return NULL;

    gtk_box_pack_start(GTK_BOX(glbl_box), new, FALSE, FALSE, 0);
    g_signal_connect(new, "clicked", G_CALLBACK(cb), ud);
    
    return new;
}

//add a text box to the main window
GTKtext_box_t*
appendTextBox(const char* placeholder, void(*cb)(GtkEntry*, gpointer), gpointer ud){
    GTKtext_box_t* new = gtk_entry_new();
    if(!new) return NULL;

    gtk_entry_set_placeholder_text(GTK_ENTRY(new), placeholder);
    gtk_widget_set_hexpand(new, TRUE);

    gtk_box_pack_start(GTK_BOX(glbl_box), new, FALSE, FALSE, 0);
    g_signal_connect(new, "activate", G_CALLBACK(cb), NULL);

    return new;
}

//callback for enter key in url bar
void 
cb_urlOnEnter(GtkEntry* entry, gpointer user_data){
    const char* url = gtk_entry_get_text(entry);
    if(!url || strlen(url) == 0) return;
    WVloadHTMLurl(url);
}

//callback for fetch button click
void 
cb_urlOnFetch(GtkButton* button, gpointer user_data){
    GTKtext_box_t* entry = GTK_WIDGET(user_data);
    if(!entry || !GTK_IS_ENTRY(entry)){
        g_printerr("[ERR] cb_urlOnFetch: invalid entry widget\n");
        return;
    }

    const char* url = gtk_entry_get_text(GTK_ENTRY(entry));
    if(!url || strlen(url) == 0){
        g_printerr("[WARN] cb_urlOnFetch: empty URL\n");
        return;
    }

    WVloadHTMLurl(url);
}

//callback for refresh button click
void 
cb_urlOnRefresh(GtkButton* button, gpointer user_data){
    WVreloadHTML();
}

//update the url bar text to match the current page URL
void 
cb_urlOnUpdate(WebKitLoadEvent load_event, gpointer user_data){
    const char* url = WVgetCurrentURL();
    if(load_event == WEBKIT_LOAD_FINISHED){
        if(url && glbl_url_entry && GTK_IS_ENTRY(glbl_url_entry)){
            gtk_entry_set_text(GTK_ENTRY(glbl_url_entry), url);
            g_print("[INFO] URL changed: %s\n", url);
        }
    }
    if(url) g_free((char*)url);
}

//not found fallback
static const char* NOT_FOUND_FB =
"<html>"
    "<body style='font-family: sans-serif; padding: 40px;'>"
        "<h1>index.html not found</h1>"
        "<p>create an index.html file in the pages directory</p>"
    "</body>"
"</html>";

//fetch failure fallback
static const char* FETCH_FAIL_FB = 
"<html>"
    "<body style='font-family: sans-serif; padding: 40px;'>"
        "<h1>failed to fetch</h1>"
        "<p>could not retrieve the URL</p>"
    "</body>"
"</html>";

//console message callback
static void 
cb_onConsoleMessage(
    WebKitUserContentManager* manager, 
    WebKitJavascriptResult* js_result, 
    gpointer user_data
){
    JSCValue* value = webkit_javascript_result_get_js_value(js_result);
    gchar* message = jsc_value_to_string(value);
    g_print("[JS CONSOLE] %s\n", message);
    g_free(message);
}

//initialize webview
GTKweb_view_t* 
WVinit(void){
    // Initialize content manager
    glbl_content_manager = webkit_user_content_manager_new();
    if(!glbl_content_manager) return NULL;

    GTKweb_view_t* new = webkit_web_view_new_with_user_content_manager(glbl_content_manager);
    if(!new) return NULL;

    gtk_widget_set_hexpand(new, TRUE);
    gtk_widget_set_vexpand(new, TRUE);
    gtk_widget_show(new);

    glbl_gtk_wv = new;
    glbl_wk_wv = WEBKIT_WEB_VIEW(new);

    gtk_box_pack_start(GTK_BOX(glbl_box), new, TRUE, TRUE, 0);

    return new;
}

//load HTML from default file
void
WVloadHTMLfile(void){
    if(!glbl_wk_wv){
        g_printerr("[ERR] WVloadHTMLfile: webview is not initialized\n");
        return;
    }


    GError* err = NULL;
    char* html = NULL;
    gsize len = 0;

    if(g_file_get_contents(DEFAULT_HTML_FILE, &html, &len, &err)){
        webkit_web_view_load_html(glbl_wk_wv, html, NULL);
        g_free(html);
        g_print("[INFO] loaded: %s\n", DEFAULT_HTML_FILE);
    }else{
        webkit_web_view_load_html(glbl_wk_wv, NOT_FOUND_FB, NULL);
        g_printerr("[ERR] could not load: %s\n", err->message);
        g_error_free(err);
    }
}

//load HTML from url
void 
WVloadHTMLurl(const char* url){
    if(!glbl_wk_wv){
        g_printerr("[ERR] WVloadHTMLurl: webview is not initialized\n");
        return;
    }else if(!url || strlen(url) == 0){
        g_printerr("[ERR] WVLoadHTMLurl: url empty\n");
        return;
    }

    char* full_url = NULL;
    if(
        g_str_has_prefix(url, "http://") ||
        g_str_has_prefix(url, "https://")||
        g_str_has_prefix(url, "file://")
    ){
        full_url = g_strdup(url);
    }else{
        full_url = g_strdup_printf("https://%s", url);
    }

    webkit_web_view_load_uri(glbl_wk_wv, full_url);
    g_print("[INFO] loading %s\n", full_url);
    g_free(full_url);
}

//reload the current page
void 
WVreloadHTML(void){
    if(!glbl_wk_wv){
        g_printerr("[ERR] WVreloadHTML: webview is not initialized\n");
        return;
    }

    const char* uri = webkit_web_view_get_uri(glbl_wk_wv);
    if(uri && strlen(uri) > 0 && !g_str_has_prefix(uri, "about:blank")){
        webkit_web_view_load_uri(glbl_wk_wv, uri);
        g_print("[INFO] reloading: %s\n", uri);
    }else{
        WVloadHTMLfile();
    }
}

//get the current url from the webview
char*
WVgetCurrentURL(void){
    if(!glbl_wk_wv) return NULL;
    const char* uri = webkit_web_view_get_uri(glbl_wk_wv);
    return uri ? g_strdup(uri): NULL;
}

//set file watch configuration 
void
fileWatchSetConfig(fileWatchConfig config){
    glbl_config = config;
}

//start file watching
void 
fileWatchStart(void){
    if(!glbl_wk_wv || glbl_config.mode == WATCH_DISABLED) return;

    fileWatchStop();

    gboolean use_monitor = FALSE;
    gboolean use_poll = FALSE;
    
    switch(glbl_config.mode){
        case WATCH_MONITOR:
            use_monitor = TRUE;
        break;
        case WATCH_POLL:
            use_poll = TRUE;
        break;
        case WATCH_HYBRID:
            use_monitor = TRUE;
            use_poll = glbl_config.fallback_on_error;
        break;
    }

    if(use_monitor){
        GFile* file = g_file_new_for_path(glbl_config.file_path);
        GError* error = NULL;

        glbl_file_monitor = g_file_monitor_file(file, G_FILE_MONITOR_NONE, NULL, &error);
        if(!glbl_file_monitor){
            g_printerr("[ERR] monitor failure: %s\n", error->message);
            g_error_free(error);
            if(!use_poll){
                g_object_unref(file);
                return;
            }
        }else{
            g_signal_connect(glbl_file_monitor, "changed", G_CALLBACK(cb_onFileChange), glbl_wk_wv);
            g_print("[INFO] monitoring file: %s\n", glbl_config.file_path);
            glbl_is_watching = TRUE;
        }
        g_object_unref(file);
    }

    if(use_poll && !glbl_file_monitor){
        glbl_poll_timer = g_timeout_add(glbl_config.poll_interval_ms, cb_onPollTimer, glbl_wk_wv);
        g_print("[INFO]: polling every %d ms\n", glbl_config.poll_interval_ms);
        glbl_is_watching = TRUE;
    }
    WVreloadHTML();
}

void 
fileWatchStop(){
    if(glbl_file_monitor){
        g_object_unref(glbl_file_monitor);
        glbl_file_monitor = NULL;
        g_print("[INFO]: file monitoring stopped\n");
    }

    if(glbl_poll_timer != 0){
        g_source_remove(glbl_poll_timer);
        glbl_poll_timer = 0;
        g_print("[INFO]: polling stopped\n");
    }

    glbl_is_watching = FALSE;
}

void 
fileWatchCleanup(){
    fileWatchStop();
}

void
cb_onFileChange(
    GFileMonitor* monitor, 
    GFile* file, 
    GFile* other_file,
    GFileMonitorEvent event_type,
    gpointer user_data
){
    if(event_type == G_FILE_MONITOR_EVENT_CHANGED || 
       event_type == G_FILE_MONITOR_EVENT_CREATED){
        glbl_wk_wv =  WEBKIT_WEB_VIEW(user_data);
        WVreloadHTML();
    }
}

gboolean 
cb_onPollTimer(gpointer user_data){
    glbl_wk_wv = WEBKIT_WEB_VIEW(user_data);
    WVreloadHTML();
    return TRUE;
}
