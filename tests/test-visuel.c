#include "dls.h"

struct ABLS_AGENT *Agent;
struct DLS_VARS *Agent_vars;

static guint current_top;
static guint published;
static gboolean published_rw;

void Info ( const gchar *function, const gchar *facility, const gchar *prefixe, guint priority,
            const gchar *format, ... )
  { (void)function; (void)facility; (void)prefixe; (void)priority; (void)format; }

guint Agent_get_top ( struct ABLS_AGENT *agent )
  { (void)agent; return current_top; }

void Dls_Monitor_mark ( struct DLS_PLUGIN *plugin, gint classe, gpointer bit )
  { (void)plugin; (void)classe; (void)bit; }

void Agent_send_mqtt_api_message ( struct ABLS_AGENT *agent, JsonNode *node, gboolean retain, gchar *topic, ... )
  { (void)agent; (void)retain; (void)topic;
    g_assert_true ( Json_has_member ( node, "rw" ) );
    published_rw = Json_get_bool ( node, "rw" );
    published++;
  }

int main ( void )
  { struct DLS_VISUEL visuel = { .tech_id = "TEST", .acronyme = "CADRAN" };
    GSList visuels = { .data = &visuel };
    struct DLS_PLUGIN plugin = { .tech_id = "TEST", .Dls_data_VISUEL = &visuels };
    struct DLS_VARS vars = {0};
    Agent_vars = &vars;

    Dls_data_VISUEL_set_rw ( &plugin, &visuel, FALSE );                                      /* Défaut: déjà en lecture seule */
    g_assert_false ( visuel.changed );

    Dls_data_VISUEL_set_rw ( &plugin, &visuel, 42 );                                                   /* Normalisé en TRUE */
    g_assert_true ( visuel.rw == TRUE );
    g_assert_true ( visuel.changed );
    Dls_data_VISUEL_apply ( &plugin );
    g_assert_cmpuint ( published, ==, 1 );
    g_assert_true ( published_rw );

    Dls_data_VISUEL_set_rw ( &plugin, &visuel, TRUE );                                        /* Inchangé: pas de publication */
    g_assert_false ( visuel.changed );

    Dls_data_VISUEL_set ( &plugin, &visuel, 12.5, TRUE, TRUE, TRUE );                     /* rw mémorisé hors action rw/ro */
    g_assert_true ( visuel.rw );
    current_top += 10;                                                                 /* Fin de la limitation de débit */
    Dls_data_VISUEL_apply ( &plugin );
    g_assert_cmpuint ( published, ==, 2 );
    g_assert_true ( published_rw );

    Dls_data_VISUEL_set_rw ( &plugin, &visuel, FALSE );
    g_assert_true ( visuel.changed );
    current_top += 10;
    Dls_data_VISUEL_apply ( &plugin );
    g_assert_cmpuint ( published, ==, 3 );
    g_assert_false ( published_rw );

    Dls_data_VISUEL_set_rw ( NULL, NULL, TRUE );
    return 0;
  }
