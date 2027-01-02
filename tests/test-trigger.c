#define ABLS_AGENT_DLS_VERSION "test"
#define main dls_agent_main
#include "../src/dls.c"
#undef main

static struct DLS_TRIGGER *run_trigger;
static struct DLS_PLUGIN *producer;
static struct DLS_PLUGIN *message_producer;
static gboolean expected_active;
static guint run_count;
static struct DLS_TRIGGER *top_trigger;
static gboolean expected_top;
static guint current_top;

guint Agent_get_top ( struct ABLS_AGENT *agent ) { return current_top; }
gboolean Agent_is_mqtt_local_connected ( struct ABLS_AGENT *agent ) { return FALSE; }
void Dls_Check_top_horaire ( void ) {}
void Dls_Stop_top_horaire ( void ) {}
void Dls_data_HORLOGE_clear ( void ) {}
void Dls_data_activer_horloge ( void ) {}
void Archive_all_thread ( void ) {}
void Distribuer_outputs ( void ) {}
void Dls_Monitor_flush ( struct DLS_PLUGIN *plugin, gpointer user_data ) {}
void Dls_Monitor_watchdog ( struct DLS_PLUGIN *plugin, gpointer user_data ) {}
void Dls_foreach_plugins_with_rd_lock ( void (*do_plugin) ( struct DLS_PLUGIN *, gpointer ), gpointer user_data )
 { g_assert_not_reached(); }
gboolean Dls_data_BI_get ( struct DLS_BI *bit ) { return FALSE; }
void Dls_data_BI_set ( struct DLS_PLUGIN *plugin, struct DLS_BI *bit, gboolean value ) {}
void Dls_data_AI_set ( struct DLS_AI *bit, gdouble value, gboolean in_range ) {}
void Dls_data_DI_set ( struct DLS_DI *bit, gboolean value ) {}
gboolean Dls_data_MONO_get ( struct DLS_MONO *bit ) { return FALSE; }
void Dls_data_MONO_set ( struct DLS_PLUGIN *plugin, struct DLS_MONO *bit, gboolean value ) {}
gboolean Dls_data_WATCHDOG_get ( struct DLS_WATCHDOG *bit ) { return TRUE; }
void Dls_data_MESSAGE_set ( struct DLS_PLUGIN *plugin, struct DLS_MESSAGE *msg ) {}
void Dls_data_MESSAGE_apply ( struct DLS_PLUGIN *plugin )
 { if (plugin == message_producer) Dls_data_TRIGGER_set_pulse ( NULL, run_trigger ); }
void Dls_data_VISUEL_apply ( struct DLS_PLUGIN *plugin ) {}
void Dls_data_WATCHDOG_apply ( struct DLS_PLUGIN *plugin ) {}
void Info ( const gchar *function, const gchar *facility, const gchar *prefixe, guint priority,
            const gchar *format, ... ) {}
void Agent_send_mqtt_api_message ( struct ABLS_AGENT *agent, JsonNode *node, gboolean retain, gchar *topic, ... ) {}

static void run_plugin ( struct DLS_PLUGIN *plugin )
 { run_count++;
   g_assert_cmpint ( Dls_data_TRIGGER_get ( run_trigger ), ==, expected_active );
   if (plugin == producer) Dls_data_TRIGGER_set_pulse ( plugin, run_trigger );
   g_assert_cmpint ( Dls_data_TRIGGER_get ( run_trigger ), ==, expected_active );
   g_assert_cmpint ( Dls_data_TRIGGER_get ( top_trigger ), ==, expected_top );
 }

static void check_top_cycle ( guint top, gboolean top_during_run )
 { current_top = top;
   expected_top = top_during_run;
   expected_active = FALSE;
   run_count = 0;
   Dls_loop();
   g_assert_cmpuint ( run_count, ==, 3 );
 }

static void check_cycle ( gboolean active_during_run )
 { expected_active = active_during_run;
   run_count = 0;
   Dls_loop();
   g_assert_cmpuint ( run_count, ==, 3 );
   g_assert_cmpint ( Dls_data_TRIGGER_get ( run_trigger ), ==, active_during_run );
 }

int main ( void )
 { struct DLS_TRIGGER trigger = {0}, top_1sec = {0};
   GSList top_triggers = { .data = &top_1sec };
   GSList triggers = { .data = &trigger, .next = &top_triggers };
   struct DLS_PLUGIN before = { .is_alias_mapped = TRUE, .is_initialized = TRUE,
                                .enable = TRUE, .go = run_plugin };
   struct DLS_PLUGIN owner = before, after = before;
   owner.Dls_data_TRIGGER = &triggers;
   GSList last = { .data = &after };
   GSList middle = { .data = &owner, .next = &last };
   GSList first = { .data = &before, .next = &middle };
   struct DLS_VARS vars = { .Dls_plugins = &first,
                            .sys_top_1sec = &top_1sec,
                            .next_top_5hz = G_MAXUINT, .next_top_2hz = G_MAXUINT, .next_top_1sec = 1,
                            .next_top_2sec = G_MAXUINT, .next_top_5sec = G_MAXUINT, .next_top_10sec = G_MAXUINT,
                            .next_top_1min = G_MAXUINT, .next_top_10min = G_MAXUINT };
   Agent_vars = &vars;
   g_rw_lock_init ( &vars.Dls_plugins_lock );
   run_trigger = &trigger;
   top_trigger = &top_1sec;

   producer = &before;
   message_producer = &after;
   check_cycle ( FALSE ); /* Les deux demandes du tour restent en attente. */
   producer = &after;
   message_producer = NULL;
   check_cycle ( TRUE );  /* Tous voient l'impulsion du tour précédent. */
   producer = NULL;
   check_cycle ( FALSE ); /* La demande maintenue ne déclenche pas de nouveau. */
   producer = &after;
   check_cycle ( FALSE ); /* Réarmement, puis demande après le propriétaire. */
   producer = NULL;
   check_cycle ( TRUE );
   check_cycle ( FALSE );

   g_strlcpy ( owner.tech_id, "TEST", sizeof owner.tech_id );
   g_strlcpy ( trigger.tech_id, "TEST", sizeof trigger.tech_id );
   g_strlcpy ( trigger.acronyme, "REQUEST", sizeof trigger.acronyme );
   JsonNode *command = Json_create();
   Json_add_string ( command, "from_agent_tech_id", "SMS" );
   g_assert_true ( Dls_set_trigger_from_mqtt ( command, "TEST", "REQUEST" ) );
   g_assert_false ( Dls_data_TRIGGER_get ( &trigger ) );
   check_cycle ( TRUE );
   check_cycle ( FALSE );
   g_assert_false ( Dls_set_trigger_from_mqtt ( command, "TEST", "MISSING" ) );
   g_assert_false ( Dls_set_trigger_from_mqtt ( command, "SYS", "TOP_1SEC" ) );
   Json_unref ( command );
   command = Json_create();
   g_assert_false ( Dls_set_trigger_from_mqtt ( command, "TEST", "REQUEST" ) );
   Json_unref ( command );

   Dls_data_TRIGGER_set_pulse ( NULL, &trigger );
   g_assert_false ( Dls_data_TRIGGER_get ( &trigger ) );
   check_cycle ( TRUE );  /* Une demande entre deux tours est visible dès le prochain. */
   check_cycle ( FALSE );

   check_top_cycle ( 1, TRUE );   /* SYS:TOP_1SEC est vu par tous les modules dès le tour où il est dû, */
   check_top_cycle ( 1, FALSE );  /* retombe au tour suivant,                                           */
   check_top_cycle ( 11, TRUE );  /* et revient une seconde plus tard.                                  */
   check_top_cycle ( 11, FALSE );
   g_rw_lock_clear ( &vars.Dls_plugins_lock );
   return 0;
 }
