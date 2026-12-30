#include "dls.h"
#include <stdarg.h>
#include <syslog.h>

struct ABLS_AGENT *Agent;
struct DLS_VARS *Agent_vars;

static gchar *audio_tech_id;
static guint sent;
static guint missing;
static gchar *last_topic;
static gchar *last_message;
static gchar *last_error;

gchar *Agent_config_get_string ( struct ABLS_AGENT *agent, gchar *name )
  { g_assert_cmpstr ( name, ==, "audio_tech_id" );
    return audio_tech_id;
  }

void Info ( const gchar *function, const gchar *facility, const gchar *prefixe, guint priority,
            const gchar *format, ... )
  { if (priority != LOG_ERR) return;
    va_list args;
    va_start ( args, format );
    g_free ( last_error );
    last_error = g_strdup_vprintf ( format, args );
    va_end ( args );
    missing++;
  }

void Agent_send_mqtt_local_message ( struct ABLS_AGENT *agent, JsonNode *node, gboolean retain, gchar *topic, ... )
  { va_list args;
    va_start ( args, topic );
    g_free ( last_topic );
    last_topic = g_strdup_vprintf ( topic, args );
    va_end ( args );
    g_free ( last_message );
    last_message = g_strdup ( Json_get_string ( node, "audio_libelle" ) );
    g_assert_false ( retain );
    sent++;
  }

int main ( void )
  { struct DLS_TRIGGER trigger = { .tech_id = "CUSTOM", .acronyme = "ZONE" };
    GSList triggers = { .data = &trigger };
    struct DLS_PLUGIN owner = { .tech_id = "CUSTOM", .Dls_data_TRIGGER = &triggers };
    GSList plugins = { .data = &owner };
    struct DLS_VARS vars = { .Dls_plugins = &plugins };
    Agent_vars = &vars;
    audio_tech_id = "CUSTOM";

    AUDIO_Send_to_zone ( "ZONE", "First" );
    AUDIO_Send_to_zone ( "ZONE", "Second" );
    g_assert_false ( Dls_data_TRIGGER_get ( &trigger ) );
    g_assert_cmpuint ( sent, ==, 2 );
    g_assert_cmpuint ( missing, ==, 0 );
    g_assert_cmpstr ( last_topic, ==, "AUDIO_ZONE/ZONE" );
    g_assert_cmpstr ( last_message, ==, "Second" );

    Dls_data_TRIGGER_apply ( &owner );
    g_assert_true ( Dls_data_TRIGGER_get ( &trigger ) );
    AUDIO_Send_to_zone ( "ZONE", "Next turn" );
    g_assert_true ( Dls_data_TRIGGER_get ( &trigger ) );
    Dls_data_TRIGGER_apply ( &owner );
    g_assert_false ( Dls_data_TRIGGER_get ( &trigger ) );
    Dls_data_TRIGGER_apply ( &owner );

    AUDIO_Send_to_zone ( "MISSING", "Still sent" );
    g_assert_false ( Dls_data_TRIGGER_get ( &trigger ) );
    g_assert_cmpuint ( missing, ==, 1 );
    g_assert_cmpstr ( last_error, ==, "TRIGGER 'CUSTOM:MISSING' not found" );
    g_assert_cmpuint ( sent, ==, 4 );
    g_assert_cmpstr ( last_topic, ==, "AUDIO_ZONE/MISSING" );
    g_assert_cmpstr ( last_message, ==, "Still sent" );

    g_strlcpy ( owner.tech_id, "AUDIO", sizeof owner.tech_id );
    audio_tech_id = NULL;
    AUDIO_Send_to_zone ( "ZONE", "Default" );
    g_assert_false ( Dls_data_TRIGGER_get ( &trigger ) );
    Dls_data_TRIGGER_apply ( &owner );
    g_assert_true ( Dls_data_TRIGGER_get ( &trigger ) );
    g_assert_cmpuint ( sent, ==, 5 );
    g_assert_cmpuint ( missing, ==, 1 );

    g_free ( last_topic );
    g_free ( last_message );
    g_free ( last_error );
    return 0;
  }
