#define ABLS_AGENT_DLS_VERSION "test"
#define main dls_agent_main
#include "../src/dls.c"
#undef main

static guint init_count, go_count, apply_count;

void Info ( const gchar *function, const gchar *facility, const gchar *prefixe, guint priority,
            const gchar *format, ... )
  { (void)function; (void)facility; (void)prefixe; (void)priority; (void)format; }

void Agent_send_mqtt_api_message ( struct ABLS_AGENT *agent, JsonNode *node, gboolean retain, gchar *format, ... )
  { (void)agent; (void)node; (void)retain; (void)format; }

gboolean Dls_data_WATCHDOG_get ( struct DLS_WATCHDOG *bit )
  { (void)bit; return TRUE; }
gboolean Dls_data_MONO_get ( struct DLS_MONO *bit )
  { return bit ? bit->etat : FALSE; }
void Dls_data_MONO_set ( struct DLS_PLUGIN *plugin, struct DLS_MONO *bit, gboolean valeur )
  { (void)plugin; if (bit) bit->etat = valeur; }
void Dls_data_MESSAGE_set ( struct DLS_PLUGIN *plugin, struct DLS_MESSAGE *msg )
  { (void)plugin; (void)msg; }
void Dls_data_TRIGGER_apply ( struct DLS_PLUGIN *plugin )
  { (void)plugin; apply_count++; }
void Dls_data_MESSAGE_apply ( struct DLS_PLUGIN *plugin )
  { (void)plugin; }
void Dls_data_VISUEL_apply ( struct DLS_PLUGIN *plugin )
  { (void)plugin; }
void Dls_data_WATCHDOG_apply ( struct DLS_PLUGIN *plugin )
  { (void)plugin; }

static void plugin_init ( struct DLS_PLUGIN *plugin )
  { g_assert_true ( plugin->is_alias_mapped );
    g_assert_false ( plugin->is_initialized );
    init_count++;
  }

static void plugin_go ( struct DLS_PLUGIN *plugin )
  { g_assert_true ( plugin->is_initialized );
    g_assert_true ( plugin->is_alias_mapped );
    g_assert_true ( plugin->enable );
    go_count++;
  }

int main ( void )
  { struct DLS_MONO comm = {0};
    struct DLS_PLUGIN plugin = { .enable = TRUE, .restart = TRUE, .init = plugin_init, .go = plugin_go, .dls_comm = &comm };
    plugin.handle = &plugin;

    Dls_run_plugin ( &plugin, NULL );
    g_assert_cmpuint ( init_count, ==, 0 );
    g_assert_cmpuint ( go_count, ==, 0 );
    g_assert_cmpuint ( apply_count, ==, 1 );
    g_assert_true ( comm.etat );
    g_assert_true ( plugin.restart );

    plugin.is_alias_mapped = TRUE;
    plugin.enable = FALSE;
    Dls_run_plugin ( &plugin, NULL );
    g_assert_cmpuint ( init_count, ==, 1 );
    g_assert_cmpuint ( go_count, ==, 0 );
    g_assert_true ( plugin.is_initialized );
    g_assert_false ( plugin.restart );

    plugin.enable = TRUE;
    plugin.restart = TRUE;
    Dls_run_plugin ( &plugin, NULL );
    g_assert_false ( plugin.restart );
    Dls_run_plugin ( &plugin, NULL );
    g_assert_cmpuint ( init_count, ==, 1 );
    g_assert_cmpuint ( go_count, ==, 2 );

    guint before_apply = apply_count;
    plugin.is_alias_mapped = FALSE;
    Dls_run_plugin ( &plugin, NULL );
    g_assert_cmpuint ( go_count, ==, 2 );
    g_assert_cmpuint ( apply_count, ==, before_apply + 1 );
    g_assert_true ( plugin.is_initialized );

    plugin.is_alias_mapped = TRUE;
    Dls_run_plugin ( &plugin, NULL );
    g_assert_cmpuint ( init_count, ==, 1 );
    g_assert_cmpuint ( go_count, ==, 3 );

    plugin.is_initialized = FALSE;
    Dls_run_plugin ( &plugin, NULL );
    g_assert_cmpuint ( init_count, ==, 2 );
    g_assert_cmpuint ( go_count, ==, 4 );
    return 0;
  }
