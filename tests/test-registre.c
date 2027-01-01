#include "dls.h"

struct ABLS_AGENT *Agent;
struct DLS_VARS *Agent_vars;

static GSList *plugins;
static gint locks;
static guint monitor_marks;

void Info ( const gchar *function, const gchar *facility, const gchar *prefixe, guint priority,
            const gchar *format, ... )
  { (void)function; (void)facility; (void)prefixe; (void)priority; (void)format; }

void Dls_Monitor_mark ( struct DLS_PLUGIN *plugin, gint classe, gpointer bit )
  { (void)plugin; (void)classe; (void)bit; monitor_marks++; }

struct DLS_PLUGIN *Dls_plugin_get_with_lock ( gchar *tech_id )
  { for (GSList *liste = plugins; liste; liste = liste->next)
     { struct DLS_PLUGIN *plugin = liste->data;
       if (!strcasecmp ( plugin->tech_id, tech_id )) { locks++; return(plugin); }
     }
    return(NULL);
  }

void Dls_plugin_unlock ( void )
  { locks--; }

static gboolean set_from_api ( const gchar *tech_id, const gchar *acronyme, const gchar *valeur )
  { gchar *payload = g_strdup_printf ( "{ \"mqtt_topic_lvl3\": \"%s\", \"mqtt_topic_lvl4\": \"%s\"%s%s }",
                                       tech_id, acronyme, (valeur ? ", \"valeur\": " : ""), (valeur ? valeur : "") );
    JsonNode *request = Json_get_from_string ( payload );
    g_assert_nonnull ( request );
    gboolean retour = Dls_data_REGISTRE_set_from_api ( request );
    Json_unref ( request );
    g_free ( payload );
    g_assert_cmpint ( locks, ==, 0 );
    return(retour);
  }

int main ( void )
  { struct DLS_REGISTRE consigne = { .tech_id = "TEST", .acronyme = "CONSIGNE", .valeur = 1.0 };
    struct DLS_REGISTRE other    = { .tech_id = "OTHER", .acronyme = "CONSIGNE", .valeur = 1.0 };
    GSList registres = { .data = &consigne };
    GSList other_registres = { .data = &other };
    struct DLS_PLUGIN plugin = { .tech_id = "TEST", .Dls_data_REGISTRE = &registres };
    struct DLS_PLUGIN other_plugin = { .tech_id = "OTHER", .Dls_data_REGISTRE = &other_registres };
    GSList other_node = { .data = &other_plugin };
    GSList plugin_node = { .data = &plugin, .next = &other_node };
    struct DLS_VARS vars = {0};
    Agent_vars = &vars;
    plugins = &plugin_node;

    g_assert_true ( set_from_api ( "TEST", "CONSIGNE", "12.5" ) );                    /* Double, dans le plugin propriétaire */
    g_assert_cmpfloat ( consigne.valeur, ==, 12.5 );
    g_assert_cmpfloat ( other.valeur, ==, 1.0 );
    g_assert_cmpuint ( monitor_marks, ==, 1 );

    g_assert_true ( set_from_api ( "test", "consigne", "7" ) );                       /* Entier JSON, casse indifférente */
    g_assert_cmpfloat ( consigne.valeur, ==, 7.0 );

    g_assert_false ( set_from_api ( "TEST", "UNKNOWN", "3.0" ) );
    g_assert_false ( set_from_api ( "NOPLUGIN", "CONSIGNE", "3.0" ) );
    g_assert_false ( set_from_api ( "TEST", "CONSIGNE", "\"3.0\"" ) );
    g_assert_false ( set_from_api ( "TEST", "CONSIGNE", "true" ) );
    g_assert_false ( set_from_api ( "TEST", "CONSIGNE", NULL ) );
    g_assert_false ( set_from_api ( "TEST", "BAD-ACRO", "3.0" ) );
    g_assert_cmpfloat ( consigne.valeur, ==, 7.0 );
    g_assert_cmpfloat ( other.valeur, ==, 1.0 );
    g_assert_cmpuint ( monitor_marks, ==, 2 );
    return 0;
  }
