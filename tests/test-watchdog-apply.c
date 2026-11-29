#include "dls.h"

struct ABLS_AGENT *Agent;
struct DLS_VARS *Agent_vars;

static guint current_top;
static guint monitor_marks;

void Info ( const gchar *function, const gchar *facility, const gchar *prefixe, guint priority,
            const gchar *format, ... )
  { (void)function; (void)facility; (void)prefixe; (void)priority; (void)format; }

guint Agent_get_top ( struct ABLS_AGENT *agent )
  { (void)agent; return current_top; }

void Dls_Monitor_mark ( struct DLS_PLUGIN *plugin, gint classe, gpointer bit )
  { (void)plugin; (void)classe; (void)bit; monitor_marks++; }

void Dls_Monitor_mark_by_tech_id ( gint classe, gchar *tech_id, gpointer bit )
  { (void)classe; (void)tech_id; (void)bit; monitor_marks++; }

int main ( void )
  { struct DLS_WATCHDOG watchdog = { .tech_id = "TEST", .acronyme = "WD" };
    struct DLS_WATCHDOG external_watchdog = { .tech_id = "EXTERNAL", .acronyme = "WD" };
    GSList watchdogs = { .data = &watchdog };
    GSList external_watchdogs = { .data = &external_watchdog };
    struct DLS_PLUGIN plugin = { .tech_id = "TEST", .Dls_data_WATCHDOG = &watchdogs };
    struct DLS_PLUGIN external = { .tech_id = "EXTERNAL", .Dls_data_WATCHDOG = &external_watchdogs };
    struct DLS_VARS vars = {0};
    Agent_vars = &vars;

    Dls_data_WATCHDOG_set ( &plugin, &watchdog, TRUE, 10 );
    Dls_data_WATCHDOG_set ( &plugin, &watchdog, FALSE, 0 );
    Dls_data_WATCHDOG_set ( &plugin, &watchdog, TRUE, 20 );
    Dls_data_WATCHDOG_set ( &plugin, &external_watchdog, TRUE, 40 );
    Dls_data_WATCHDOG_set ( &plugin, &external_watchdog, FALSE, 0 );
    g_assert_cmpuint ( watchdog.top, ==, 0 );
    g_assert_false ( watchdog.etat );
    g_assert_false ( Dls_data_WATCHDOG_get ( &external_watchdog ) );
    Dls_data_WATCHDOG_apply ( &plugin );
    g_assert_cmpuint ( watchdog.top, ==, current_top + 20 );
    g_assert_true ( watchdog.etat );
    g_assert_false ( Dls_data_WATCHDOG_get ( &external_watchdog ) );
    g_assert_cmpuint ( monitor_marks, ==, 1 );
    Dls_data_WATCHDOG_apply ( &external );
    g_assert_cmpint ( Dls_data_WATCHDOG_get_time ( &external_watchdog ), ==, 40 );
    g_assert_cmpuint ( monitor_marks, ==, 2 );

    current_top = 5;
    Dls_data_WATCHDOG_set ( &plugin, &watchdog, FALSE, 0 );
    Dls_data_WATCHDOG_set ( &plugin, &watchdog, TRUE, 30 );
    Dls_data_WATCHDOG_set ( &plugin, &watchdog, FALSE, 0 );
    Dls_data_WATCHDOG_apply ( &plugin );
    g_assert_cmpuint ( watchdog.top, ==, 20 );
    g_assert_true ( watchdog.etat );
    g_assert_cmpuint ( monitor_marks, ==, 2 );
    Dls_data_WATCHDOG_apply ( &plugin );
    g_assert_false ( watchdog.etat );

    Dls_data_WATCHDOG_set ( &plugin, &watchdog, FALSE, 0 );
    Dls_data_WATCHDOG_apply ( &plugin );
    g_assert_false ( watchdog.etat );
    Dls_data_WATCHDOG_apply ( &plugin );
    g_assert_false ( watchdog.etat );

    current_top = 8;
    Dls_data_WATCHDOG_set ( &plugin, &watchdog, TRUE, 7 );
    Dls_data_WATCHDOG_apply ( &plugin );
    g_assert_cmpuint ( watchdog.top, ==, 15 );
    g_assert_true ( watchdog.etat );
    g_assert_cmpuint ( monitor_marks, ==, 3 );

    Dls_data_WATCHDOG_set ( &external, &external_watchdog, FALSE, 0 );
    Dls_data_WATCHDOG_apply ( &external );
    g_assert_cmpint ( Dls_data_WATCHDOG_get_time ( &external_watchdog ), ==, 32 );
    Dls_data_WATCHDOG_set ( &plugin, &external_watchdog, TRUE, 50 );
    Dls_data_WATCHDOG_apply ( &plugin );
    g_assert_cmpint ( Dls_data_WATCHDOG_get_time ( &external_watchdog ), ==, 32 );
    Dls_data_WATCHDOG_apply ( &external );
    g_assert_cmpint ( Dls_data_WATCHDOG_get_time ( &external_watchdog ), ==, 50 );
    g_assert_cmpuint ( monitor_marks, ==, 4 );
    return 0;
  }
