#include "../src/plugins.c"

struct ABLS_AGENT *Agent;
struct DLS_VARS *Agent_vars;
static gint api_abi;
static guint load_requests;
static guint regeneration_requests;
static gboolean compatible_codec;
static gboolean agent_running = TRUE;
static gboolean plugin_enabled = TRUE;
static gchar *last_running_status;
static guint status_count;
static GString *status_history;

void Agent_send_mqtt_api_message ( struct ABLS_AGENT *agent, JsonNode *node, gboolean retain, gchar *format, ... )
  { (void)agent;
    g_assert_false ( retain );
    va_list args;
    va_start ( args, format );
    gchar *topic = g_strdup_vprintf ( format, args );
    va_end ( args );
    g_assert_true ( g_str_has_prefix ( topic, "DLS_STATUS/" ) );
    const gchar *status = Json_get_string ( node, "running_status" );
    g_assert_nonnull ( status );
    if (status_history) g_string_append_printf ( status_history, "%s=%s;", topic + strlen ( "DLS_STATUS/" ), status );
    g_free ( topic );
    g_assert_true ( g_utf8_validate ( status, -1, NULL ) );
    g_free ( last_running_status );
    last_running_status = g_strdup ( status );
    status_count++;
  }

void Info ( const gchar *function, const gchar *facility, const gchar *prefixe, guint priority,
            const gchar *format, ... )
  { (void)function; (void)facility; (void)prefixe; (void)priority; (void)format; }

gpointer Agent_status_push ( struct ABLS_AGENT *agent, gchar *format, ... )
  { (void)agent; (void)format; return NULL; }
void Agent_status_pop ( struct ABLS_AGENT *agent, gpointer handle )
  { (void)agent; (void)handle; }
guint Agent_get_top ( struct ABLS_AGENT *agent )
  { (void)agent; return 0; }
gboolean Agent_is_running ( struct ABLS_AGENT *agent )
  { (void)agent; return agent_running; }

JsonNode *Http_Post_to_global_API ( struct ABLS_AGENT *agent, gchar *uri, JsonNode *payload )
  { (void)agent;
    if (!strcmp ( uri, "/run/dls/plugins" ))
     { JsonNode *result = Json_create();
       Json_add_int ( result, "http_code", 200 );
       Json_add_int ( result, "nbr_plugins", 1 );
       JsonArray *plugins = Json_add_array ( result, "plugins" );
       JsonNode *plugin = Json_create();
       Json_add_string ( plugin, "tech_id", "TEST" );
       json_array_add_element ( plugins, plugin );
       return result;
     }
    g_assert_cmpint ( Json_get_int ( payload, "dls_abi_version" ), ==, DLS_ABI_VERSION );
    JsonNode *result = Json_create();
    if (!strcmp ( uri, "/run/dls/compil" ))
     { regeneration_requests++;
       Json_add_int ( result, "http_code", 500 );
       return result;
     }
    g_assert_cmpstr ( uri, ==, "/run/dls/load" );
    load_requests++;
    Json_add_int ( result, "http_code", api_abi == -409 ? 409 : api_abi < 0 ? 0 : 200 );
    Json_add_int ( result, "dls_abi_version", api_abi );
    Json_add_string ( result, "name", "test" );
    Json_add_string ( result, "shortname", "test" );
    Json_add_bool ( result, "enable", plugin_enabled );
    Json_add_array ( result, "agent_tech_ids" );
    gchar *codec = g_strdup_printf (
        "unsigned int abi_version(void) { return %d; }\n"
        "char *version(void) { return \"test\"; }\n"
        "int remap_all_alias(void *p) { (void)p; return 1; }\n"
        "void Init(void *p) { (void)p; }\n"
        "void Go(void *p) { (void)p; }\n",
        compatible_codec ? DLS_ABI_VERSION : DLS_ABI_VERSION + 1 );
    Json_add_string ( result, "codec", codec );
    g_free ( codec );
    return result;
  }

#define STUB_CREATE(type) \
  void Dls_data_##type##_create_by_array ( JsonArray *array, guint index, JsonNode *element, gpointer data ) \
   { (void)array; (void)index; (void)element; (void)data; }
STUB_CREATE(CI) STUB_CREATE(CH) STUB_CREATE(REGISTRE) STUB_CREATE(AI)
STUB_CREATE(DI) STUB_CREATE(TRIGGER) STUB_CREATE(DO) STUB_CREATE(AO) STUB_CREATE(MONO)
STUB_CREATE(BI) STUB_CREATE(VISUEL) STUB_CREATE(MESSAGE) STUB_CREATE(WATCHDOG)
STUB_CREATE(TEMPO) STUB_CREATE(HORLOGE)
#undef STUB_CREATE

#define STUB_LOOKUP(type) \
  struct DLS_##type *Dls_data_##type##_lookup ( gchar *tech_id, gchar *acronyme ) \
   { (void)tech_id; (void)acronyme; return NULL; }
STUB_LOOKUP(BI) STUB_LOOKUP(MONO) STUB_LOOKUP(AI) STUB_LOOKUP(DI)
STUB_LOOKUP(MESSAGE) STUB_LOOKUP(WATCHDOG) STUB_LOOKUP(TRIGGER)
#undef STUB_LOOKUP

void Dls_Monitor_stop ( struct DLS_PLUGIN *plugin )
  { (void)plugin; }
void Dls_Monitor_clear ( struct DLS_PLUGIN *plugin, gpointer data )
  { (void)plugin; (void)data; }
void Dls_Save_Data_to_API ( struct DLS_PLUGIN *plugin )
  { (void)plugin; }
void Dls_data_MESSAGE_free_all ( struct DLS_PLUGIN *plugin )
  { (void)plugin; }

static void build_plugin ( const gchar *tech_id, const gchar *abi_function )
  { gchar *source = g_strdup_printf (
        "%s\n"
      "int remap_count, init_count, mapping_result = 1;\n"
        "char *version(void) { return \"test\"; }\n"
      "int remap_all_alias(void *p) { (void)p; remap_count++; return mapping_result; }\n"
      "void Init(void *p) { (void)p; if (remap_count) init_count++; }\n"
        "void Go(void *p) { (void)p; }\n", abi_function );
    gchar *source_file = g_strdup_printf ( "%s.c", tech_id );
    gchar *target_file = g_strdup_printf ( "libdls-%s.so", tech_id );
    GError *error = NULL;
    g_assert_true ( g_file_set_contents ( source_file, source, -1, &error ) );
    g_assert_no_error ( error );

    gchar *argv[] = { "gcc", "-shared", "-fPIC", source_file, "-o", target_file, NULL };
    gint status;
    g_assert_true ( g_spawn_sync ( NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL, &status, &error ) );
    g_assert_no_error ( error );
    g_assert_true ( g_spawn_check_wait_status ( status, &error ) );
    g_assert_no_error ( error );

    g_assert_cmpint ( g_unlink ( source_file ), ==, 0 );
    g_free ( source );
    g_free ( source_file );
    g_free ( target_file );
  }

static void check_plugin ( const gchar *tech_id, const gchar *abi_function, gboolean expected )
  { build_plugin ( tech_id, abi_function );
    g_clear_pointer ( &last_running_status, g_free );
    struct DLS_PLUGIN plugin = {0};
    g_strlcpy ( plugin.tech_id, tech_id, sizeof(plugin.tech_id) );
    g_assert_cmpint ( Dls_Dlopen_plugin ( &plugin ), ==, expected );
    if (expected)
     { g_assert_nonnull ( plugin.handle );
       g_assert_nonnull ( plugin.go );
       g_assert_cmpint ( dlclose ( plugin.handle ), ==, 0 );
     }
    else
     { g_assert_null ( plugin.handle );
       g_assert_nonnull ( last_running_status );
       g_assert_cmpstr ( last_running_status, !=, "Running" );
     }
    gchar *target_file = g_strdup_printf ( "libdls-%s.so", tech_id );
    g_assert_cmpint ( g_unlink ( target_file ), ==, 0 );
    g_free ( target_file );
  }

static void run_import_task ( struct DLS_VARS *vars, gboolean reload )
  { vars->Thread_import_plugin_pool = Run_thread_pool_init ( "test_dls_import", Dls_Importer_un_plugin, NULL, 1, 0 );
    g_assert_nonnull ( vars->Thread_import_plugin_pool );
    Dls_queue_import ( vars->Thread_import_plugin_pool, "TEST", reload );
    Run_thread_pool_end ( vars->Thread_import_plugin_pool, TRUE );
    vars->Thread_import_plugin_pool = NULL;
  }

static void check_stopped_import ( void )
  { struct DLS_VARS vars = {0};
    Agent_vars = &vars;
    g_rw_lock_init ( &vars.Dls_plugins_lock );
    api_abi = DLS_ABI_VERSION;
    load_requests = 0;
    guint previous_status_count = status_count;
    agent_running = FALSE;

    run_import_task ( &vars, FALSE );

    agent_running = TRUE;
    g_assert_cmpuint ( load_requests, ==, 0 );
    g_assert_cmpuint ( status_count, ==, previous_status_count );
    g_assert_null ( vars.Dls_plugins );
    g_rw_lock_clear ( &vars.Dls_plugins_lock );
  }

static gboolean remap_ok ( struct DLS_PLUGIN *plugin )
  { (void)plugin; return(TRUE); }

static void check_sys_unload_resets_shortcuts ( void )
  { struct DLS_VARS vars = {0};
    struct DLS_PLUGIN *sys = g_new0 ( struct DLS_PLUGIN, 1 ), *other = g_new0 ( struct DLS_PLUGIN, 1 );
    struct DLS_TRIGGER top = {0};
    struct DLS_BI flipflop = {0};
    struct DLS_AI par_min = {0};
    Agent_vars = &vars;
    g_rw_lock_init ( &vars.Dls_plugins_lock );
    g_strlcpy ( sys->tech_id, "SYS", sizeof(sys->tech_id) );
    g_strlcpy ( other->tech_id, "OTHER", sizeof(other->tech_id) );
    sys->remap_all_alias = other->remap_all_alias = remap_ok;
    vars.Dls_plugins = g_slist_append ( NULL, other );
    vars.Dls_plugins = g_slist_append ( vars.Dls_plugins, sys );
    vars.sys_top_1sec = &top;
    vars.sys_flipflop_1sec = &flipflop;
    vars.sys_bit_par_min = &par_min;

    Dls_Decharger_un_plugin ( "SYS" );                                 /* OTHER est remappé, sans remettre les raccourcis */
    g_assert_null ( vars.sys_top_1sec );
    g_assert_null ( vars.sys_flipflop_1sec );
    g_assert_null ( vars.sys_bit_par_min );
    Dls_Decharger_un_plugin ( "OTHER" );
    g_assert_null ( vars.Dls_plugins );
    g_rw_lock_clear ( &vars.Dls_plugins_lock );
  }

static void check_import ( gint expected_api_abi, gboolean loaded )
  { struct DLS_VARS vars = {0};
    Agent_vars = &vars;
    g_rw_lock_init ( &vars.Dls_plugins_lock );
    api_abi = expected_api_abi;
    load_requests = 0;
    regeneration_requests = 0;
    compatible_codec = FALSE;
    g_clear_pointer ( &last_running_status, g_free );

    run_import_task ( &vars, FALSE );
    g_assert_cmpuint ( load_requests, ==, 1 );
    g_assert_cmpuint ( regeneration_requests, ==, (!loaded && expected_api_abi == DLS_ABI_VERSION) ? 1 : 0 );
    g_assert_cmpint ( vars.Dls_plugins != NULL, ==, loaded );
    if (loaded)
     { g_assert_null ( last_running_status );                 /* Au démarrage, le statut n'est publié qu'après le remap global */
       g_assert_null ( Dls_plugin_get_with_lock ( "ABSENT" ) );
       g_assert_true ( g_rw_lock_writer_trylock ( &vars.Dls_plugins_lock ) );
       g_rw_lock_writer_unlock ( &vars.Dls_plugins_lock );

       struct DLS_PLUGIN *plugin = Dls_plugin_get_with_lock ( "TEST" );
       g_assert_nonnull ( plugin );
       g_assert_false ( g_rw_lock_writer_trylock ( &vars.Dls_plugins_lock ) );
       g_assert_false ( plugin->is_alias_mapped );                     /* Au démarrage, seul le remap global mappe les alias */
       Dls_plugin_unlock();
       g_assert_true ( g_rw_lock_writer_trylock ( &vars.Dls_plugins_lock ) );
       g_rw_lock_writer_unlock ( &vars.Dls_plugins_lock );

       Dls_plugins_remap_all_alias();
       Dls_plugin_publish_all_running_status();
       plugin = Dls_plugin_get_with_lock ( "TEST" );
       g_assert_nonnull ( plugin );
       g_assert_true ( plugin->is_alias_mapped );
       g_assert_false ( plugin->is_initialized );
       Dls_plugin_unlock();
       g_assert_cmpstr ( last_running_status, ==, plugin_enabled ? "Running" : "Not running" );
       Dls_Activer_plugin ( "TEST", FALSE );
       g_assert_cmpstr ( last_running_status, ==, "Not running" );
       plugin = Dls_plugin_get_with_lock ( "TEST" );
       g_assert_nonnull ( plugin );
       g_assert_false ( plugin->enable );
       Dls_plugin_unlock();
       Dls_Activer_plugin ( "TEST", TRUE );
       g_assert_cmpstr ( last_running_status, ==, "Running" );
       plugin = Dls_plugin_get_with_lock ( "TEST" );
       g_assert_nonnull ( plugin );
       g_assert_true ( plugin->enable );
       Dls_plugin_unlock();
       Dls_Decharger_plugins();
       g_assert_cmpstr ( last_running_status, ==, "unloaded" );
       g_assert_null ( vars.Dls_plugins );
     }
    else
     { g_assert_nonnull ( last_running_status );
       g_assert_cmpstr ( last_running_status, !=, "Running" );
       g_assert_cmpstr ( last_running_status, !=, "Not running" );
     }
    if (g_file_test ( "TEST.c", G_FILE_TEST_EXISTS )) g_assert_cmpint ( g_unlink ( "TEST.c" ), ==, 0 );
    if (g_file_test ( "libdls-TEST.so", G_FILE_TEST_EXISTS )) g_assert_cmpint ( g_unlink ( "libdls-TEST.so" ), ==, 0 );
    g_rw_lock_clear ( &vars.Dls_plugins_lock );
  }

static guint sentinel_remaps;

static gboolean remap_sentinel ( struct DLS_PLUGIN *plugin )
  { (void)plugin;
    sentinel_remaps++;
    g_assert_false ( g_rw_lock_reader_trylock ( &Agent_vars->Dls_plugins_lock ) );    /* Remap sous verrou en écriture */
    for (GSList *entry = Agent_vars->Dls_plugins; entry; entry = entry->next)
     { struct DLS_PLUGIN *dependency = entry->data;
       if (!strcmp ( dependency->tech_id, "TEST" )) return TRUE;
     }
    return FALSE;
  }

static void check_initial_import ( const gchar *matching )
  { struct DLS_VARS vars = {0};
    struct DLS_PLUGIN sentinel = {0};
    Agent_vars = &vars;
    g_rw_lock_init ( &vars.Dls_plugins_lock );
    g_strlcpy ( sentinel.tech_id, "SENTINEL", sizeof(sentinel.tech_id) );
    sentinel.handle = &sentinel;
    sentinel.remap_all_alias = remap_sentinel;
    sentinel.is_initialized = TRUE;
    vars.Dls_plugins = g_slist_append ( NULL, &sentinel );
    sentinel_remaps = 0;
    api_abi = DLS_ABI_VERSION;
    load_requests = 0;
    regeneration_requests = 0;
    build_plugin ( "TEST", matching );
    status_history = g_string_new ( NULL );

    Dls_Importer_plugins();

    g_assert_cmpstr ( status_history->str, ==, "SENTINEL=Not running;TEST=Running;" );   /* Pas de 'Not mapped' transitoire */
    g_string_free ( status_history, TRUE );
    status_history = NULL;

    g_assert_cmpuint ( load_requests, ==, 1 );
    g_assert_cmpuint ( regeneration_requests, ==, 0 );
    struct DLS_PLUGIN *plugin = Dls_plugin_get_with_lock ( "TEST" );
    g_assert_nonnull ( plugin );
    gint *remaps = dlsym ( plugin->handle, "remap_count" );
    gint *inits = dlsym ( plugin->handle, "init_count" );
    gint *mapping_result = dlsym ( plugin->handle, "mapping_result" );
    g_assert_nonnull ( remaps );
    g_assert_nonnull ( inits );
    g_assert_nonnull ( mapping_result );
    g_assert_cmpint ( *remaps, ==, 1 );
    g_assert_cmpint ( *inits, ==, 0 );
    g_assert_true ( plugin->is_alias_mapped );
    g_assert_false ( plugin->is_initialized );
    g_assert_cmpstr ( last_running_status, ==, "Running" );
    g_assert_cmpuint ( sentinel_remaps, ==, 1 );
    g_assert_true ( sentinel.is_alias_mapped );
    g_assert_null ( vars.Thread_import_plugin_pool );

    *mapping_result = 0;
    Dls_plugin_unlock();
    Dls_plugins_remap_all_alias();
    Dls_plugin_publish_all_running_status();
    plugin = Dls_plugin_get_with_lock ( "TEST" );
    g_assert_nonnull ( plugin );
    g_assert_false ( plugin->is_alias_mapped );
    Dls_plugin_unlock();
    g_assert_cmpstr ( last_running_status, ==, "Not mapped" );
    Dls_Activer_plugin ( "TEST", FALSE );
    g_assert_cmpstr ( last_running_status, ==, "Not running" );
    Dls_Activer_plugin ( "TEST", TRUE );
    g_assert_cmpstr ( last_running_status, ==, "Not mapped" );
    plugin = Dls_plugin_get_with_lock ( "TEST" );
    g_assert_nonnull ( plugin );
    mapping_result = dlsym ( plugin->handle, "mapping_result" );
    g_assert_nonnull ( mapping_result );
    *mapping_result = 1;
    Dls_plugin_unlock();
    Dls_plugins_remap_all_alias();
    Dls_plugin_publish_all_running_status();
    plugin = Dls_plugin_get_with_lock ( "TEST" );
    g_assert_nonnull ( plugin );
    g_assert_true ( plugin->is_alias_mapped );
    Dls_plugin_unlock();
    g_assert_cmpstr ( last_running_status, ==, "Running" );

    sentinel.enable = TRUE;
    Dls_plugin_publish_all_running_status();
    status_history = g_string_new ( NULL );
    Dls_Decharger_un_plugin ( "TEST" );
    g_assert_cmpstr ( status_history->str, ==, "SENTINEL=Not mapped;TEST=unloaded;" );    /* Dépendant republié */
    g_string_free ( status_history, TRUE );
    status_history = NULL;
    sentinel.enable = FALSE;
    g_assert_cmpstr ( last_running_status, ==, "unloaded" );
    g_assert_false ( sentinel.is_alias_mapped );
    g_assert_true ( sentinel.is_initialized );

    compatible_codec = TRUE;
    run_import_task ( &vars, TRUE );
    g_assert_cmpuint ( regeneration_requests, ==, 0 );
    g_assert_true ( sentinel.is_alias_mapped );
    g_assert_true ( sentinel.is_initialized );
    plugin = Dls_plugin_get_with_lock ( "TEST" );
    g_assert_nonnull ( plugin );
    g_assert_true ( plugin->is_alias_mapped );
    g_assert_false ( plugin->is_initialized );
    Dls_plugin_unlock();
    Dls_Decharger_un_plugin ( "TEST" );
    g_assert_false ( sentinel.is_alias_mapped );
    g_slist_free ( vars.Dls_plugins );
    g_rw_lock_clear ( &vars.Dls_plugins_lock );
    g_assert_cmpint ( g_unlink ( "libdls-TEST.so" ), ==, 0 );
    g_assert_cmpint ( g_unlink ( "TEST.c" ), ==, 0 );
  }

int main ( void )
  { GError *error = NULL;
    gchar *original_dir = g_get_current_dir();
    gchar *test_dir = g_dir_make_tmp ( "dls-abi-test-XXXXXX", &error );
    g_assert_no_error ( error );
    g_assert_nonnull ( test_dir );
    g_assert_cmpint ( g_chdir ( test_dir ), ==, 0 );

    gchar *matching = g_strdup_printf ( "unsigned int abi_version(void) { return %d; }", DLS_ABI_VERSION );
    gchar *mismatching = g_strdup_printf ( "unsigned int abi_version(void) { return %d; }", DLS_ABI_VERSION + 1 );
    check_plugin ( "MATCH", matching, TRUE );
    check_plugin ( "PREVIOUS", "unsigned int abi_version(void) { return 5; }", FALSE );
    check_plugin ( "OLD", "", FALSE );
    check_plugin ( "WRONG", mismatching, FALSE );
    g_assert_true ( g_str_has_prefix ( last_running_status, "ABI mismatch:" ) );
    gchar *missing_go = g_strdup_printf ( "%s\n#define Go MissingGo", matching );
    check_plugin ( "MISSING_GO", missing_go, FALSE );
    g_assert_cmpstr ( last_running_status, ==, "Missing symbol: Go" );
    g_free ( missing_go );
    check_stopped_import();
    check_sys_unload_resets_shortcuts();
    check_initial_import ( matching );
    build_plugin ( "TEST", matching );
    check_import ( DLS_ABI_VERSION, TRUE );
    build_plugin ( "TEST", matching );
    check_import ( DLS_ABI_VERSION + 1, FALSE );
    build_plugin ( "TEST", matching );
    check_import ( -1, FALSE );
    g_assert_cmpstr ( last_running_status, ==, "API load failed: no response" );
    build_plugin ( "TEST", matching );
    check_import ( -409, FALSE );
    g_assert_nonnull ( strstr ( last_running_status, "incompatible DLS ABI" ) );
    plugin_enabled = FALSE;
    build_plugin ( "TEST", matching );
    check_import ( DLS_ABI_VERSION, TRUE );
    plugin_enabled = TRUE;
    build_plugin ( "TEST", "" );
    check_import ( DLS_ABI_VERSION, FALSE );
    g_assert_true ( g_str_has_prefix ( last_running_status, "Missing symbol: abi_version" ) );
    g_free ( matching );
    g_free ( mismatching );

    check_import ( DLS_ABI_VERSION, FALSE );
    g_assert_true ( g_str_has_prefix ( last_running_status, "ABI mismatch:" ) );

    g_assert_true ( g_file_set_contents ( "BROKEN.c", "invalid C source", -1, &error ) );
    g_assert_no_error ( error );
    g_assert_false ( Dls_Compiler_source_dls ( "BROKEN" ) );
    g_assert_true ( g_str_has_prefix ( last_running_status, "Compilation failed: gcc exit code" ) );
    g_assert_cmpint ( g_unlink ( "BROKEN.c" ), ==, 0 );

    GString *long_status = g_string_new ( NULL );
    for (guint i = 0; i < 129; i++) g_string_append ( long_status, "\xC3\xA9" );
    Dls_plugin_send_running_status ( "TEST", "%s", long_status->str );
    g_assert_cmpstr ( last_running_status, ==, long_status->str );
    g_string_free ( long_status, TRUE );
    g_clear_pointer ( &last_running_status, g_free );

    g_assert_cmpint ( g_chdir ( original_dir ), ==, 0 );
    g_assert_cmpint ( g_rmdir ( test_dir ), ==, 0 );
    g_free ( test_dir );
    g_free ( original_dir );
    return 0;
  }
