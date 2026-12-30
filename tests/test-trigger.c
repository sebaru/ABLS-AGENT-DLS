#define ABLS_AGENT_DLS_VERSION "test"
#define main dls_agent_main
#include "../src/dls.c"
#undef main

static struct DLS_TRIGGER *run_trigger;
static gboolean request_during_run;
static gboolean request_during_message_apply;
static gboolean observed_during_run;

gboolean Dls_data_MONO_get ( struct DLS_MONO *bit ) { return FALSE; }
void Dls_data_MONO_set ( struct DLS_PLUGIN *plugin, struct DLS_MONO *bit, gboolean value ) {}
gboolean Dls_data_WATCHDOG_get ( struct DLS_WATCHDOG *bit ) { return TRUE; }
void Dls_data_MESSAGE_set ( struct DLS_PLUGIN *plugin, struct DLS_MESSAGE *msg ) {}
void Dls_data_MESSAGE_apply ( struct DLS_PLUGIN *plugin )
 { if (request_during_message_apply) Dls_data_TRIGGER_set_pulse ( NULL, run_trigger ); }
void Dls_data_VISUEL_apply ( struct DLS_PLUGIN *plugin ) {}
void Dls_data_WATCHDOG_apply ( struct DLS_PLUGIN *plugin ) {}
void Info ( const gchar *function, const gchar *facility, const gchar *prefixe, guint priority,
            const gchar *format, ... ) {}
void Agent_send_mqtt_api_message ( struct ABLS_AGENT *agent, JsonNode *node, gboolean retain, gchar *topic, ... ) {}

static void run_plugin ( struct DLS_PLUGIN *plugin )
 { observed_during_run = Dls_data_TRIGGER_get ( run_trigger );
   if (request_during_run) Dls_data_TRIGGER_set_pulse ( plugin, run_trigger );
   g_assert_cmpint ( Dls_data_TRIGGER_get ( run_trigger ), ==, observed_during_run );
 }

int main ( void )
 { struct DLS_TRIGGER trigger = {0};
   struct DLS_TRIGGER other = {0};
   GSList own = { .data = &trigger };
   GSList other_list = { .data = &other };
   struct DLS_PLUGIN owner = { .Dls_data_TRIGGER = &own, .handle = &owner,
                               .is_alias_mapped = TRUE, .is_initialized = TRUE,
                               .enable = TRUE, .go = run_plugin };
   struct DLS_PLUGIN producer = { .Dls_data_TRIGGER = &other_list };
   struct DLS_PLUGIN another_producer = {0};

   g_assert_false ( Dls_data_TRIGGER_get ( &trigger ) );
   Dls_data_TRIGGER_set_pulse ( &producer, &trigger );
   g_assert_false ( Dls_data_TRIGGER_get ( &trigger ) );
   Dls_data_TRIGGER_set_pulse ( &another_producer, &trigger );
   g_assert_false ( Dls_data_TRIGGER_get ( &trigger ) );
   Dls_data_TRIGGER_apply ( &producer );
   g_assert_false ( Dls_data_TRIGGER_get ( &trigger ) );

   run_trigger = &trigger;
   Dls_run_plugin ( &owner, NULL );
   g_assert_false ( observed_during_run );
   g_assert_true ( Dls_data_TRIGGER_get ( &trigger ) );

   request_during_run = TRUE;
   Dls_run_plugin ( &owner, NULL );
   g_assert_true ( observed_during_run );
   g_assert_false ( Dls_data_TRIGGER_get ( &trigger ) );

   request_during_run = FALSE;
   Dls_run_plugin ( &owner, NULL );
   g_assert_false ( observed_during_run );
   g_assert_false ( Dls_data_TRIGGER_get ( &trigger ) );

   request_during_run = TRUE;
   Dls_run_plugin ( &owner, NULL );
   g_assert_false ( observed_during_run );
   g_assert_true ( Dls_data_TRIGGER_get ( &trigger ) );
   request_during_run = FALSE;
   Dls_run_plugin ( &owner, NULL );
   g_assert_true ( observed_during_run );
   g_assert_false ( Dls_data_TRIGGER_get ( &trigger ) );

   request_during_message_apply = TRUE;
   Dls_run_plugin ( &owner, NULL );
   g_assert_false ( observed_during_run );
   g_assert_true ( Dls_data_TRIGGER_get ( &trigger ) );
   request_during_message_apply = FALSE;
   Dls_run_plugin ( &owner, NULL );
   g_assert_true ( observed_during_run );
   g_assert_false ( Dls_data_TRIGGER_get ( &trigger ) );
   return 0;
 }
