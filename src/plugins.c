/******************************************************************************************************************************/
/* ABLS-AGENT-DLS/plugins.c  -> Gestion des plugins pour DLS                                                                  */
/* Projet Abls-Habitat                   Gestion d'habitat                                    dim. 02 janv. 2011 19:04:47 CET */
/* Auteur: LEFEVRE Sebastien                                                                                                  */
/******************************************************************************************************************************/
/*
 * plugins.c
 * This file is part of Abls-Habitat
 *
 * Copyright (C) 1988-2026 - Sébastien LEFÈVRE
 *
 * ABLS-AGENT-DLS is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * ABLS-AGENT-DLS is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with ABLS-AGENT-DLS; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin St, Fifth Floor,
 * Boston, MA  02110-1301  USA
 */

 #include <glib.h>
 #include <string.h>
 #include <stdio.h>
 #include <dlfcn.h>
 #include <sys/stat.h>
 #include <sys/types.h>
 #include <fcntl.h>
 #include <unistd.h>
 #include <sys/file.h>                                                                /* Gestion des verrous sur les fichiers */
 #include <sys/wait.h>
 #include <sys/sysinfo.h>
 #include <errno.h>
 #include <stdarg.h>

/************************************************** Prototypes de fonctions ***************************************************/
 #include "dls.h"

 #define FACILITY_PLUGIN "plugin"

 struct DLS_IMPORT_TASK
  { gchar *tech_id;
    gboolean reload;
  };

 static GMutex import_locks[64];

/******************************************************************************************************************************/
/* Dls_plugin_send_running_status: Publie l'etat d'execution courant d'un plugin                                              */
/* Entrée: le tech_id du plugin, le format du statut et ses arguments                                                          */
/* Sortie: Néant                                                                                                              */
/******************************************************************************************************************************/
 static void Dls_plugin_send_running_status ( const gchar *tech_id, const gchar *format, ... )
  { va_list args;
    va_start ( args, format );
    gchar *message = g_strdup_vprintf ( format, args );
    va_end ( args );
    gchar *status = g_utf8_make_valid ( message, -1 );
    JsonNode *node = Json_create();
    if (node)
     { Json_add_string ( node, "running_status", status );
       Agent_send_mqtt_api_message ( Agent, node, FALSE, "DLS_STATUS/%s", tech_id );
       Json_unref ( node );
     }
    else Info ( __func__, FACILITY_PLUGIN, tech_id, LOG_ERR, "Cannot publish running status: memory error" );
    g_free ( status );
    g_free ( message );
  }
/******************************************************************************************************************************/
/* Dls_plugin_publish_one_running_status: Publie l'etat d'execution effectif du plugin en parametre, s'il a évolué            */
/* Entrée: le plugin, protege contre les modifications concurrentes                                                           */
/* Sortie: Néant                                                                                                              */
/******************************************************************************************************************************/
 static void Dls_plugin_publish_one_running_status ( struct DLS_PLUGIN *plugin )
  { const gchar *new_running_status = !plugin->enable ? "Not running" :
                                      !plugin->is_alias_mapped ? "Not mapped" : "Running";
    if (new_running_status != plugin->running_status)
     { plugin->running_status = new_running_status;
       Dls_plugin_send_running_status ( plugin->tech_id, "%s", new_running_status );
     }
  }
/******************************************************************************************************************************/
/* Dls_plugin_publish_all_running_status_cb: Publie l'etat d'execution effectif du plugin en parametre, s'il a évolué         */
/* Entrée: le plugin, protege contre les modifications concurrentes                                                           */
/* Sortie: Néant                                                                                                              */
/******************************************************************************************************************************/
 static void Dls_plugin_publish_all_running_status_cb ( struct DLS_PLUGIN *plugin, gpointer user_data )
  { Dls_plugin_publish_one_running_status ( plugin ); }
/******************************************************************************************************************************/
/* Dls_plugin_publish_all_running_status: Publie l'etat d'execution effectif de tous les plugins                              */
/* Entrée: Néant                                                                                                              */
/* Sortie: Néant                                                                                                              */
/******************************************************************************************************************************/
 void Dls_plugin_publish_all_running_status ( void )
  { Dls_foreach_plugins_with_wr_lock ( Dls_plugin_publish_all_running_status_cb, NULL ); }
/******************************************************************************************************************************/
/* Dls_plugin_get_with_lock: Recherche un plugin par tech_id et protège sa durée de vie                                       */
/* Entrée: Le tech_id du plugin a récupérer                                                                                   */
/* Sortie: NULL sans verrou, ou le plugin avec le verrou de lecture à libérer via Dls_plugin_unlock                           */
/******************************************************************************************************************************/
 struct DLS_PLUGIN *Dls_plugin_get_with_lock ( gchar *tech_id )
  { g_rw_lock_reader_lock ( &Agent_vars->Dls_plugins_lock );
    GSList *liste = Agent_vars->Dls_plugins;
    while (liste)
     { struct DLS_PLUGIN *plugin;
       plugin = (struct DLS_PLUGIN *)liste->data;
       if ( ! strcasecmp(plugin->tech_id, tech_id ) )
        { return(plugin); }
       liste = liste->next;
     }
    g_rw_lock_reader_unlock ( &Agent_vars->Dls_plugins_lock );
    return(NULL);
  }
/******************************************************************************************************************************/
/* Dls_plugin_unlock: Libère le verrou conservé par une recherche réussie via Dls_plugin_get_with_lock                         */
/* Entrée: Néant                                                                                                             */
/* Sortie: Néant                                                                                                             */
/******************************************************************************************************************************/
 void Dls_plugin_unlock ( void )
  { g_rw_lock_reader_unlock ( &Agent_vars->Dls_plugins_lock ); }
/******************************************************************************************************************************/
/* Dls_sys_bits_reset: Oublie les raccourcis vers les bits du plugin SYS, avant libération de celui-ci                        */
/* Entrée: rien                                                                                                               */
/* Sortie: les pointeurs Agent_vars->sys_* valent NULL                                                                        */
/* Synchronisation: prend Dls_plugins_lock en écriture, Dls_loop ne les utilise que sous le verrou de lecture                */
/******************************************************************************************************************************/
 static void Dls_sys_bits_reset ( void )
  { g_rw_lock_writer_lock ( &Agent_vars->Dls_plugins_lock );
    Agent_vars->sys_flipflop_5hz   = NULL;
    Agent_vars->sys_flipflop_2hz   = NULL;
    Agent_vars->sys_flipflop_1sec  = NULL;
    Agent_vars->sys_flipflop_2sec  = NULL;
    Agent_vars->sys_mqtt_connected = NULL;
    Agent_vars->sys_top_5hz        = NULL;
    Agent_vars->sys_top_2hz        = NULL;
    Agent_vars->sys_top_1sec       = NULL;
    Agent_vars->sys_top_5sec       = NULL;
    Agent_vars->sys_top_10sec      = NULL;
    Agent_vars->sys_top_1min       = NULL;
    Agent_vars->sys_bit_par_min    = NULL;
    g_rw_lock_writer_unlock ( &Agent_vars->Dls_plugins_lock );
  }
/******************************************************************************************************************************/
/* Dls_take_plugin_by_tech_id: Recupere le plugin depuis son tech_id et le retire de la liste                                 */
/* Entrée: Le tech_id du plugin a récupérer                                                                                   */
/* Sortie: le plugin DLS ou NULL si besoin                                                                                    */
/******************************************************************************************************************************/
 static struct DLS_PLUGIN *Dls_take_plugin_by_tech_id ( gchar *tech_id )
  { struct DLS_PLUGIN *found = NULL;

    g_rw_lock_writer_lock ( &Agent_vars->Dls_plugins_lock );
    GSList *liste = Agent_vars->Dls_plugins;
    while (liste)
     { struct DLS_PLUGIN *plugin;
       plugin = (struct DLS_PLUGIN *)liste->data;
       if ( ! strcasecmp(plugin->tech_id, tech_id ) )
        { found = plugin; break; }
       liste = liste->next;
     }
    if(found) { Agent_vars->Dls_plugins = g_slist_remove(Agent_vars->Dls_plugins, found); }
    g_rw_lock_writer_unlock ( &Agent_vars->Dls_plugins_lock );
    return(found);
  }
/******************************************************************************************************************************/
/* Dls_foreach_plugins_with_rd_lock: Parcours les plugins et applique la fonction passée en paramètre                         */
/* Entrée : la fonction à appliquer à chaque plugin, et le user_data à lui transmettre                                        */
/* Sortie : rien                                                                                                              */
/* Synchronisation: conserve Dls_plugins_lock en lecture pendant chaque appel du callback                                     */
/******************************************************************************************************************************/
 void Dls_foreach_plugins_with_rd_lock ( void (*do_plugin) (struct DLS_PLUGIN *plugin, gpointer user_data), gpointer user_data )
  { g_rw_lock_reader_lock ( &Agent_vars->Dls_plugins_lock );
    GSList *liste = Agent_vars->Dls_plugins;
    while (liste)
     { struct DLS_PLUGIN *plugin = liste->data;
       do_plugin( plugin, user_data );
       liste = liste->next;
     }
    g_rw_lock_reader_unlock ( &Agent_vars->Dls_plugins_lock );
  }
/******************************************************************************************************************************/
/* Dls_foreach_plugins_with_wr_lock: Parcours les plugins en excluant tout autre accès à la liste                             */
/* Entrée : la fonction à appliquer à chaque plugin, et le user_data à lui transmettre                                        */
/* Sortie : rien                                                                                                              */
/* Synchronisation: conserve Dls_plugins_lock en écriture pendant chaque appel du callback                                    */
/******************************************************************************************************************************/
 void Dls_foreach_plugins_with_wr_lock ( void (*do_plugin) (struct DLS_PLUGIN *plugin, gpointer user_data), gpointer user_data )
  { g_rw_lock_writer_lock ( &Agent_vars->Dls_plugins_lock );
    GSList *liste = Agent_vars->Dls_plugins;
    while (liste)
     { struct DLS_PLUGIN *plugin = liste->data;
       do_plugin( plugin, user_data );
       liste = liste->next;
     }
    g_rw_lock_writer_unlock ( &Agent_vars->Dls_plugins_lock );
  }
/******************************************************************************************************************************/
/* Dls_Activer_plugin: Active ou désactive un plugin                                                                          */
/* Entrée: le tech_id du plugin et son état d'activation                                                                      */
/* Sortie: Rien                                                                                                               */
/******************************************************************************************************************************/
 void Dls_Activer_plugin ( gchar *tech_id, gboolean actif )
  { if (!String_is_valid_tech_id ( tech_id ))
     { Info( __func__, FACILITY_PLUGIN, NULL, LOG_ERR, "tech_id is not valid or null.");
       return;
     }
    struct DLS_PLUGIN *plugin = Dls_plugin_get_with_lock ( tech_id );
    if (!plugin)
     { Info( __func__, FACILITY_PLUGIN, NULL, LOG_ERR, "Plugin '%s' not found", tech_id );
       return;
     }

    if (actif)
     { plugin->enable = TRUE;
       plugin->conso  = 0.0;
       plugin->start_date = time(NULL);
       Info( __func__, FACILITY_PLUGIN, plugin->tech_id, LOG_NOTICE, "'%s' enabled (%s)", plugin->tech_id, plugin->name );
     }
    else
     { plugin->enable = FALSE;
       plugin->conso  = 0.0;
       plugin->start_date = 0;
       Info( __func__, FACILITY_PLUGIN, plugin->tech_id, LOG_NOTICE, "'%s' disabled (%s)", plugin->tech_id, plugin->name );
     }
    Dls_plugin_publish_one_running_status ( plugin );
    Dls_plugin_unlock();
  }
/******************************************************************************************************************************/
/* Dls_Save_CodeC_to_disk: Enregistre un codec sur le disque pour le tech_id en parametre                                     */
/* Entrée: Le tech_id du DLS a sauver, et le codeC associé                                                                    */
/* Sortie: FALSE si erreur                                                                                                    */
/******************************************************************************************************************************/
 static gboolean Dls_Save_CodeC_to_disk ( gchar *tech_id, gchar *codec )
  { gchar source_file[128];

    Info( __func__, FACILITY_PLUGIN, tech_id, LOG_NOTICE, "Saving '%s' to disk started", tech_id );
    g_snprintf( source_file, sizeof(source_file), "%s.c", tech_id );
    gint id_fichier = open( source_file, O_WRONLY | O_CREAT, S_IRUSR | S_IWUSR );
    if (id_fichier<0 || lockf( id_fichier, F_TLOCK, 0 ) )
     { Info( __func__, FACILITY_PLUGIN, tech_id, LOG_WARNING, "Open file '%s' for write failed (%s)",
             source_file, strerror(errno) );
       if (id_fichier >= 0) close(id_fichier);
       Dls_plugin_send_running_status ( tech_id, "Cannot open plugin source for writing" );
       return(FALSE);
     }
    if (ftruncate ( id_fichier, 0 ) != 0)
     { Info( __func__, FACILITY_PLUGIN, tech_id, LOG_ERR, "Truncate file '%s' failed (%s)", source_file, strerror(errno) );
       close ( id_fichier );
       Dls_plugin_send_running_status ( tech_id, "Cannot truncate plugin source" );
       return(FALSE);
     }

    gsize taille_codec = strlen(codec), written = 0;
    while (written < taille_codec)
     { ssize_t count = write ( id_fichier, codec + written, taille_codec - written );
       if (count < 0 && errno == EINTR) continue;
       if (count <= 0)
        { Info( __func__, FACILITY_PLUGIN, tech_id, LOG_ERR, "Write to file '%s' failed (%s)",
                source_file, count < 0 ? strerror(errno) : "short write" );
          close ( id_fichier );
          Dls_plugin_send_running_status ( tech_id, "Cannot write plugin source" );
          return(FALSE);
        }
       written += count;
     }
    if (close ( id_fichier ) != 0)
     { Info( __func__, FACILITY_PLUGIN, tech_id, LOG_ERR, "Close file '%s' failed (%s)", source_file, strerror(errno) );
       Dls_plugin_send_running_status ( tech_id, "Cannot close plugin source" );
       return(FALSE);
     }
    Info( __func__, FACILITY_PLUGIN, tech_id, LOG_DEBUG, "Write %zu bytes to file '%s' OK.", taille_codec, source_file );
    return(TRUE);
  }
/******************************************************************************************************************************/
/* Compiler_source_dls: Compilation de la source DLS en librairie                                                             */
/* Entrée: Le tech_id du DLS a compiler, et le codeC associé                                                                  */
/* Sortie: FALSE si erreur                                                                                                    */
/******************************************************************************************************************************/
 static gboolean Dls_Compiler_source_dls( gchar *tech_id )
  { gchar source_file[128], target_file[128];

    Info( __func__, FACILITY_PLUGIN, tech_id, LOG_NOTICE, "Compilation of '%s' started", tech_id );
    gpointer status_handle = Agent_status_push ( Agent, "Compilation of plugin '%s' in progress", tech_id );
    gint top = Agent_get_top ( Agent );
    g_snprintf( source_file, sizeof(source_file), "%s.c", tech_id );
    g_snprintf( target_file, sizeof(target_file),  "libdls-%s.so", tech_id );
    Info( __func__, FACILITY_PLUGIN, tech_id, LOG_DEBUG, "Starting GCC." );

    gint pidgcc = fork();
    if (pidgcc<0)
     { Info( __func__, FACILITY_PLUGIN, tech_id, LOG_WARNING, "Fils: envoi erreur Fork GCC '%s'", tech_id );
       Dls_plugin_send_running_status ( tech_id, "Cannot start compiler: %s", strerror(errno) );
       Agent_status_pop ( Agent, status_handle );
       return(FALSE);
     }
    else if (!pidgcc)
     { execlp( "gcc", "gcc",
               "-I/usr/include/glib-2.0", "-I/usr/lib/glib-2.0/include", "-I/usr/lib64/glib-2.0/include",
               "-I/usr/lib/i386-linux-gnu/glib-2.0/include", "-I/usr/lib/x86_64-linux-gnu/glib-2.0/include",
               "-I/usr/include/json-glib-1.0", "-I/usr/include/sysprof-4",
               "-I/usr/include/libmount", "-I/usr/include/blkid",
               "-shared", "--no-gnu-unique", "-Wno-unused-variable", "-ggdb", "-Wall", "-lm",
               source_file, "-fPIC", "-o", target_file, NULL );
       _exit(127);
     }

    Info( __func__, FACILITY_PLUGIN, tech_id, LOG_DEBUG, "Waiting for gcc to finish pid %d", pidgcc );
    gint wcode;
    pid_t waited;
    do { waited = waitpid ( pidgcc, &wcode, 0 ); } while (waited < 0 && errno == EINTR);
    if (waited < 0)
     { Info( __func__, FACILITY_PLUGIN, tech_id, LOG_ERR, "Waiting for gcc failed: %s", strerror(errno) );
       Dls_plugin_send_running_status ( tech_id, "Cannot wait for compiler: %s", strerror(errno) );
       Agent_status_pop ( Agent, status_handle );
       return(FALSE);
     }
    gint gcc_return_code = (WIFEXITED(wcode) ? WEXITSTATUS(wcode) : -1);
    Info( __func__, FACILITY_PLUGIN, tech_id, LOG_DEBUG, "gcc pid %d is down with return code %d", pidgcc, gcc_return_code );
    if (gcc_return_code != 0)
     { unlink(target_file);
       Info( __func__, FACILITY_PLUGIN, tech_id, LOG_ERR, "Compilation of '%s' failed (gcc return code %d)", tech_id, gcc_return_code );
       Dls_plugin_send_running_status ( tech_id, "Compilation failed: gcc exit code %d", gcc_return_code );
       Agent_status_pop ( Agent, status_handle );
       return(FALSE);
     }
    Info( __func__, FACILITY_PLUGIN, tech_id, LOG_INFO, "Compilation of '%s' finished in %06.1fs", tech_id, (Agent_get_top ( Agent ) - top)/10.0 );
    Agent_status_pop ( Agent, status_handle );
    return(TRUE);
  }
/******************************************************************************************************************************/
/* Dls_Dlopen_plugin: Ouverture dyamique d'un plugin dont la structure est en parametre                                       */
/* Entrée: Le plugin D.L.S                                                                                                    */
/* Sortie: FALSE si problème                                                                                                  */
/******************************************************************************************************************************/
 static gboolean Dls_Dlopen_plugin ( struct DLS_PLUGIN *plugin )
  { gchar nom_fichier[128];
    g_snprintf( nom_fichier, sizeof(nom_fichier), "./libdls-%s.so", plugin->tech_id );

    if (plugin->handle)                                /* Si deja chargé, on le décharge. A ce niveau, dls est stoppé (mutex) */
     { if (dlclose( plugin->handle ))
        { Info( __func__, FACILITY_PLUGIN, plugin->tech_id, LOG_NOTICE, "'%s': dlclose error '%s' (%s)",
                plugin->tech_id, dlerror(), plugin->shortname );
        }
       plugin->handle = NULL;
       Info( __func__, FACILITY_PLUGIN, plugin->tech_id, LOG_NOTICE, "'%s' unloaded (%s)", plugin->tech_id, plugin->shortname );
     }

    plugin->handle = dlopen( nom_fichier, RTLD_LOCAL | RTLD_NOW );                          /* Ouverture du fichier librairie */
    if (!plugin->handle)
     { const gchar *error = dlerror();
       Info( __func__, FACILITY_PLUGIN, plugin->tech_id, LOG_WARNING, "'%s': dlopen failed (%s)", plugin->tech_id, error );
       Dls_plugin_send_running_status ( plugin->tech_id, "dlopen failed: %s", error );
       return(FALSE);
     }

    guint (*abi_version)(void) = dlsym ( plugin->handle, "abi_version" );
    guint plugin_abi = abi_version ? abi_version() : 0;
    if (!abi_version || plugin_abi != DLS_ABI_VERSION)
     { Info( __func__, FACILITY_PLUGIN, plugin->tech_id, LOG_WARNING,
             "'%s': plugin DLS ABI is missing or incompatible (agent ABI %d)", plugin->tech_id, DLS_ABI_VERSION );
       if (abi_version) Dls_plugin_send_running_status ( plugin->tech_id, "ABI mismatch: plugin=%u, agent=%u", plugin_abi, DLS_ABI_VERSION );
       else Dls_plugin_send_running_status ( plugin->tech_id, "Missing symbol: abi_version (agent ABI %u)", DLS_ABI_VERSION );
       dlclose ( plugin->handle );
       plugin->handle = NULL;
       return(FALSE);
     }

    plugin->version = dlsym( plugin->handle, "version" );                                         /* Recherche de la fonction */
    if (!plugin->version)
     { Info( __func__, FACILITY_PLUGIN, plugin->tech_id, LOG_WARNING, "'%s' does not provide version function", plugin->tech_id );
       Dls_plugin_send_running_status ( plugin->tech_id, "Missing symbol: version" );
       dlclose( plugin->handle );
       plugin->handle = NULL;
       return(FALSE);
     }

    plugin->remap_all_alias = dlsym( plugin->handle, "remap_all_alias" );                         /* Recherche de la fonction */
    if (!plugin->remap_all_alias)
     { Info( __func__, FACILITY_PLUGIN, plugin->tech_id, LOG_WARNING, "'%s' does not provide remap_all_alias function", plugin->tech_id );
       Dls_plugin_send_running_status ( plugin->tech_id, "Missing symbol: remap_all_alias" );
       dlclose( plugin->handle );
       plugin->handle = NULL;
       return(FALSE);
     }

    plugin->init = dlsym( plugin->handle, "Init" );                                          /* Recherche de la fonction Init */
    if (!plugin->init)
     { Info( __func__, FACILITY_PLUGIN, plugin->tech_id, LOG_WARNING, "'%s' does not provide init() function", plugin->tech_id );
       Dls_plugin_send_running_status ( plugin->tech_id, "Missing symbol: Init" );
       dlclose( plugin->handle );
       plugin->handle = NULL;
       return(FALSE);
     }
/*------------------------------------------------------- Init des variables -------------------------------------------------*/
    plugin->conso = 0.0;
    if (plugin->enable) plugin->start_date = time(NULL);
                   else plugin->start_date = 0;

/*------------------------------------------------------- Chargement GO ------------------------------------------------------*/
    plugin->go = dlsym( plugin->handle, "Go" );                                              /* Recherche de la fonction 'Go' */
    if (!plugin->go)
     { Info( __func__, FACILITY_PLUGIN, plugin->tech_id, LOG_WARNING, "'%s' failed sur absence GO", plugin->tech_id );
       Dls_plugin_send_running_status ( plugin->tech_id, "Missing symbol: Go" );
       dlclose( plugin->handle );
       plugin->handle = NULL;
       return(FALSE);
     }

    Info( __func__, FACILITY_PLUGIN, plugin->tech_id, LOG_NOTICE, "'%s' dlopened (%s)", plugin->tech_id, plugin->shortname );
    return(TRUE);
  }
/******************************************************************************************************************************/
/* Dls_plugin_remap_one_alias: remap les alias et pointeurs internes d'un plugin                                              */
/* Entrée: le plugin                                                                                                          */
/* Sortie : met à jour is_alias_mapped selon le résultat du plugin                                                            */
/* Synchronisation: appelée via Dls_foreach_plugins_with_wr_lock (Dls_plugins_lock en écriture)                               */
/******************************************************************************************************************************/
 static void Dls_plugin_remap_one_alias ( struct DLS_PLUGIN *plugin, gpointer user_data )
  { plugin->is_alias_mapped = plugin->remap_all_alias(plugin);
    if (!plugin->is_alias_mapped)
       { Info( __func__, FACILITY_PLUGIN, plugin->tech_id, LOG_WARNING, "Alias mapping incomplete for '%s'", plugin->tech_id ); }
    else Info( __func__, FACILITY_PLUGIN, plugin->tech_id, LOG_DEBUG, "Remapping Alias for '%s' OK", plugin->tech_id );

    if (!strcasecmp ( plugin->tech_id, "SYS" ) )                           /* Mapping des bits internes pour le plugin "SYS" */
     { Agent_vars->sys_flipflop_5hz   = Dls_data_BI_lookup   ( "SYS", "FLIPFLOP_5HZ" );
       Agent_vars->sys_flipflop_2hz   = Dls_data_BI_lookup   ( "SYS", "FLIPFLOP_2HZ" );
       Agent_vars->sys_flipflop_1sec  = Dls_data_BI_lookup   ( "SYS", "FLIPFLOP_1SEC" );
       Agent_vars->sys_flipflop_2sec  = Dls_data_BI_lookup   ( "SYS", "FLIPFLOP_2SEC" );
       Agent_vars->sys_mqtt_connected = Dls_data_BI_lookup   ( "SYS", "MQTT_CONNECTED" );
       Agent_vars->sys_top_5hz        = Dls_data_TRIGGER_lookup ( "SYS", "TOP_5HZ" );
       Agent_vars->sys_top_2hz        = Dls_data_TRIGGER_lookup ( "SYS", "TOP_2HZ" );
       Agent_vars->sys_top_1sec       = Dls_data_TRIGGER_lookup ( "SYS", "TOP_1SEC" );
       Agent_vars->sys_top_5sec       = Dls_data_TRIGGER_lookup ( "SYS", "TOP_5SEC" );
       Agent_vars->sys_top_10sec      = Dls_data_TRIGGER_lookup ( "SYS", "TOP_10SEC" );
       Agent_vars->sys_top_1min       = Dls_data_TRIGGER_lookup ( "SYS", "TOP_1MIN" );
       Agent_vars->sys_bit_par_min    = Dls_data_AI_lookup   ( "SYS", "BIT_PAR_MIN" );
     }

    plugin->dls_osyn_acquit             = Dls_data_DI_lookup   ( plugin->tech_id, "OSYN_ACQUIT" );
    plugin->dls_comm                    = Dls_data_MONO_lookup ( plugin->tech_id, "COMM" );
    plugin->dls_memsa_ok                = Dls_data_MONO_lookup ( plugin->tech_id, "MEMSA_OK" );
    plugin->dls_memsa_defaut            = Dls_data_MONO_lookup ( plugin->tech_id, "MEMSA_DEFAUT" );
    plugin->dls_memsa_defaut_fixe       = Dls_data_MONO_lookup ( plugin->tech_id, "MEMSA_DEFAUT_FIXE" );
    plugin->dls_memsa_alarme            = Dls_data_MONO_lookup ( plugin->tech_id, "MEMSA_ALARME" );
    plugin->dls_memsa_alarme_fixe       = Dls_data_MONO_lookup ( plugin->tech_id, "MEMSA_ALARME_FIXE" );
    plugin->dls_memssb_veille           = Dls_data_MONO_lookup ( plugin->tech_id, "MEMSSB_VEILLE" );
    plugin->dls_memssb_alerte           = Dls_data_MONO_lookup ( plugin->tech_id, "MEMSSB_ALERTE" );
    plugin->dls_memssb_alerte_fixe      = Dls_data_MONO_lookup ( plugin->tech_id, "MEMSSB_ALERTE_FIXE" );
    plugin->dls_memssp_ok               = Dls_data_MONO_lookup ( plugin->tech_id, "MEMSSP_OK" );
    plugin->dls_memssp_derangement      = Dls_data_MONO_lookup ( plugin->tech_id, "MEMSSP_DERANGEMENT" );
    plugin->dls_memssp_derangement_fixe = Dls_data_MONO_lookup ( plugin->tech_id, "MEMSSP_DERANGEMENT_FIXE" );
    plugin->dls_memssp_danger           = Dls_data_MONO_lookup ( plugin->tech_id, "MEMSSP_DANGER" );
    plugin->dls_memssp_danger_fixe      = Dls_data_MONO_lookup ( plugin->tech_id, "MEMSSP_DANGER_FIXE" );
    plugin->dls_msg_comm_ok             = Dls_data_MESSAGE_lookup ( plugin->tech_id, "MSG_COMM_OK" );
    plugin->dls_msg_comm_hs             = Dls_data_MESSAGE_lookup ( plugin->tech_id, "MSG_COMM_HS" );

    if (plugin->Agent_IO_COMMs) g_slist_free ( plugin->Agent_IO_COMMs );         /* Recalcul des dépendances de communication */
    plugin->Agent_IO_COMMs = NULL;
    GSList *Agent_tech_id_list = plugin->Agent_tech_ids;
    while (Agent_tech_id_list)
     { gchar *agent_tech_id = Agent_tech_id_list->data;
       struct DLS_WATCHDOG *watchdog = Dls_data_WATCHDOG_lookup ( agent_tech_id, "IO_COMM" );
       if (watchdog) plugin->Agent_IO_COMMs = g_slist_prepend ( plugin->Agent_IO_COMMs, watchdog );
       else
        { Info( __func__, FACILITY_PLUGIN, plugin->tech_id, LOG_WARNING, "Missing IO_COMM dependency '%s'", agent_tech_id ); }
       Agent_tech_id_list = g_slist_next ( Agent_tech_id_list );
     }
  }
/******************************************************************************************************************************/
/* Dls_plugins_remap_all_alias: remap les alias de tous les plugins                                                           */
/* Entrée: rien                                                                                                               */
/* Sortie : les résultats sont conservés dans les plugins                                                                     */
/******************************************************************************************************************************/
 static void Dls_plugins_remap_all_alias ( void )
  { Dls_foreach_plugins_with_wr_lock ( Dls_plugin_remap_one_alias, NULL ); }
/******************************************************************************************************************************/
/* Dls_Importer_un_plugin: Ajoute ou Recharge un plugin dans la liste des plugins. Fait parti d'un thread_pool                */
/* Entrée: le tech_id associé                                                                                                 */
/* Sortie: Néant                                                                                                              */
/******************************************************************************************************************************/
 void Dls_Importer_un_plugin ( gpointer data, gpointer user_data )
  { struct DLS_IMPORT_TASK *task = data;
    if (!Agent_is_running ( Agent )) goto agent_stopping;
    gchar *tech_id = task->tech_id;
    gchar nom_fichier[60];
    g_snprintf( nom_fichier, sizeof(nom_fichier), "libdls-%s.so", tech_id );
    JsonNode *request = NULL, *api_result = NULL;
    GMutex *lock = &import_locks[g_str_hash ( tech_id ) % G_N_ELEMENTS ( import_locks )];
    g_mutex_lock ( lock );

    gboolean already_loaded = Dls_plugin_get_with_lock ( tech_id ) != NULL;
    if (already_loaded) Dls_plugin_unlock();
    if (task->reload)
     { if (already_loaded) Dls_Decharger_un_plugin ( tech_id );
       if (g_unlink ( nom_fichier ) && errno != ENOENT)
        { Info( __func__, FACILITY_PLUGIN, tech_id, LOG_ERR, "'%s': Cannot remove old plugin: %s", tech_id, strerror(errno) );
          Dls_plugin_send_running_status ( tech_id, "Cannot remove old plugin: %s", strerror(errno) );
          goto end;
        }
     }
    else if (already_loaded) goto end;

    Info( __func__, FACILITY_PLUGIN, tech_id, LOG_INFO, "Importing plugin '%s'", tech_id );
    request = Json_create();
    if (!request)
     { Info( __func__, FACILITY_PLUGIN, tech_id, LOG_ERR, "'%s': Memory error", tech_id );
       Dls_plugin_send_running_status ( tech_id, "Cannot load plugin: memory error" );
       goto end;
     }
    Json_add_string ( request, "tech_id", tech_id );
    Json_add_int ( request, "dls_abi_version", DLS_ABI_VERSION );

    api_result = Http_Post_to_global_API ( Agent, "/run/dls/load", request );
    if (!api_result || Json_get_int ( api_result, "http_code" ) != 200)
     { gint code = api_result ? Json_get_int ( api_result, "http_code" ) : 0;
       Info( __func__, FACILITY_PLUGIN, tech_id, LOG_ERR, "'%s': API load failed (HTTP %d)", tech_id, code );
       if (code == 409) Dls_plugin_send_running_status ( tech_id, "API load failed: incompatible DLS ABI (agent=%u)", DLS_ABI_VERSION );
       else if (code) Dls_plugin_send_running_status ( tech_id, "API load failed: HTTP %d", code );
       else Dls_plugin_send_running_status ( tech_id, "API load failed: no response" );
       goto end;
     }
    if (!Json_has_member ( api_result, "dls_abi_version" ) ||
        Json_get_int ( api_result, "dls_abi_version" ) != DLS_ABI_VERSION)
     { Info( __func__, FACILITY_PLUGIN, tech_id, LOG_ERR, "'%s': API and agent DLS ABI differ (agent ABI %d)",
             tech_id, DLS_ABI_VERSION );
       Dls_plugin_send_running_status ( tech_id, "API DLS ABI missing or incompatible (agent=%u)", DLS_ABI_VERSION );
       goto end;
     }
    if (!Json_get_string ( api_result, "name" ) || !Json_get_string ( api_result, "shortname" ) ||
        !Json_get_array ( api_result, "agent_tech_ids" ))
     { Info( __func__, FACILITY_PLUGIN, tech_id, LOG_ERR, "'%s': Incomplete plugin metadata", tech_id );
       Dls_plugin_send_running_status ( tech_id, "Incomplete plugin metadata" );
       goto end;
     }

    if (!g_file_test ( nom_fichier, G_FILE_TEST_IS_REGULAR ))                          /* Création du code codec et libirairie */
     { gchar *codec = Json_get_string ( api_result, "codec" );
       if (!codec || !*codec)
        { Info ( __func__, FACILITY_PLUGIN, tech_id, LOG_ERR, "Plugin source is missing" );
          Dls_plugin_send_running_status ( tech_id, "Plugin source is missing" );
          goto regenerate;
        }
       if (!Dls_Save_CodeC_to_disk ( tech_id, codec ) || !Dls_Compiler_source_dls ( tech_id ))
        { goto regenerate; }
     }

    struct DLS_PLUGIN *plugin = g_try_malloc0 ( sizeof (struct DLS_PLUGIN) ); /* Création d'une nouvelle structure DLS_PLUGIN */
    if (!plugin)
     { Info( __func__, FACILITY_PLUGIN, tech_id, LOG_ERR, "'%s': Memory error", tech_id );
       Dls_plugin_send_running_status ( tech_id, "Cannot allocate plugin: memory error" );
       goto end;
     }
    g_strlcpy ( plugin->tech_id,   tech_id, sizeof(plugin->tech_id) );
    g_strlcpy ( plugin->name,      Json_get_string ( api_result, "name" ),      sizeof(plugin->name) );
    g_strlcpy ( plugin->shortname, Json_get_string ( api_result, "shortname" ), sizeof(plugin->shortname) );
    plugin->enable = Json_get_bool ( api_result, "enable" );
    if (!Dls_Dlopen_plugin ( plugin ))
     { g_free ( plugin ); goto regenerate; }

/********************************* Chargement des nouveaux CI *****************************************************************/
    Json_foreach_array_element ( api_result, "mnemos_CI", Dls_data_CI_create_by_array, plugin );
    Json_foreach_array_element ( api_result, "mnemos_CH", Dls_data_CH_create_by_array, plugin );
    Json_foreach_array_element ( api_result, "mnemos_REGISTRE", Dls_data_REGISTRE_create_by_array, plugin );
    Json_foreach_array_element ( api_result, "mnemos_AI", Dls_data_AI_create_by_array, plugin );
    Json_foreach_array_element ( api_result, "mnemos_DI", Dls_data_DI_create_by_array, plugin );
    Json_foreach_array_element ( api_result, "mnemos_TRIGGER", Dls_data_TRIGGER_create_by_array, plugin );
    Json_foreach_array_element ( api_result, "mnemos_DO", Dls_data_DO_create_by_array, plugin );
    Json_foreach_array_element ( api_result, "mnemos_AO", Dls_data_AO_create_by_array, plugin );
    Json_foreach_array_element ( api_result, "mnemos_MONO", Dls_data_MONO_create_by_array, plugin );
    Json_foreach_array_element ( api_result, "mnemos_BI", Dls_data_BI_create_by_array, plugin );
    Json_foreach_array_element ( api_result, "mnemos_VISUEL", Dls_data_VISUEL_create_by_array, plugin );
    Json_foreach_array_element ( api_result, "mnemos_MESSAGE", Dls_data_MESSAGE_create_by_array, plugin );
    Json_foreach_array_element ( api_result, "mnemos_WATCHDOG", Dls_data_WATCHDOG_create_by_array, plugin );
    Json_foreach_array_element ( api_result, "mnemos_TEMPO", Dls_data_TEMPO_create_by_array, plugin );
    Json_foreach_array_element ( api_result, "mnemos_HORLOGE", Dls_data_HORLOGE_create_by_array, plugin );

/******************************************* Calcul des agent_tech_ids de dependances *****************************************/
    if (plugin->Agent_tech_ids) { g_slist_free_full ( plugin->Agent_tech_ids, (GDestroyNotify) g_free ); plugin->Agent_tech_ids = NULL; }

    GList *Agent_tech_ids = json_array_get_elements ( Json_get_array ( api_result, "agent_tech_ids" ) );
    GList *agent_tech_ids = Agent_tech_ids;
    while(agent_tech_ids)
     { JsonNode *element = agent_tech_ids->data;
       gchar *agent_tech_id = Json_get_string ( element, "agent_tech_id" );
       if (agent_tech_id)
        { plugin->Agent_tech_ids = g_slist_append ( plugin->Agent_tech_ids, g_strdup ( agent_tech_id ) ); }
       agent_tech_ids = g_list_next(agent_tech_ids);
     }
    g_list_free(Agent_tech_ids);

    g_rw_lock_writer_lock( &Agent_vars->Dls_plugins_lock );              /* On stoppe DLS pour éviter la compilation multiple */
    Agent_vars->Dls_plugins = g_slist_append( Agent_vars->Dls_plugins, plugin );                          /* Ajout à la liste */
    g_rw_lock_writer_unlock( &Agent_vars->Dls_plugins_lock );
                 /* Remap que si reload (via API/Mqtt). Au startup, pas besoin du remap_all_alias unitaire car fait au global */
    if (task->reload)
     { Dls_plugins_remap_all_alias();                              /* Forcement après l'ajout du plugin dans la liste globale */
       Dls_plugin_publish_all_running_status ();                                    /* Met a jour tous les status des plugins */
     }
    goto end;

regenerate:
    if (task->reload)                                       /* Ne pas boucler sur le RELOAD publié par l'API après compilation */
     { Info( __func__, FACILITY_PLUGIN, tech_id, LOG_ERR, "'%s': Cannot load plugin on MQTT reload", tech_id ); }
    else
     { Info( __func__, FACILITY_PLUGIN, tech_id, LOG_NOTICE, "'%s': Requesting DLS regeneration", tech_id );
       JsonNode *result = Http_Post_to_global_API ( Agent, "/run/dls/compil", request );
       if (!result || Json_get_int ( result, "http_code" ) != 200)
        { Info( __func__, FACILITY_PLUGIN, tech_id, LOG_ERR, "'%s': DLS regeneration failed", tech_id ); }
       else Info( __func__, FACILITY_PLUGIN, tech_id, LOG_INFO, "'%s': DLS compilation queued; waiting for MQTT reload", tech_id );
       if (result) Json_unref ( result );
     }
end:
    if (api_result) Json_unref(api_result);
    if (request) Json_unref(request);
    g_mutex_unlock ( lock );

agent_stopping:
    g_free ( task->tech_id );
    g_free ( task );
  }
/******************************************************************************************************************************/
/* Dls_queue_import: Ajoute une tâche d'importation de plugin dans la file d'attente                                          */
/* Entrée: tech_id du plugin à importer                                                                                       */
/*         reload indique si le plugin doit être rechargé                                                                     */
/* Sortie: Néant                                                                                                              */
/******************************************************************************************************************************/
 static void Dls_queue_import ( struct ABLS_RUN_POOL *pool, gchar *tech_id, gboolean reload )
  { if (!String_is_valid_tech_id ( tech_id ))
     { Info( __func__, FACILITY_PLUGIN, tech_id, LOG_ERR, "Invalid plugin tech_id" ); return; }
    struct DLS_IMPORT_TASK *task = g_new ( struct DLS_IMPORT_TASK, 1 );
    task->tech_id = g_ascii_strup ( tech_id, -1 );
    task->reload = reload;
    if (!Run_thread_pool_push ( pool, task ))
     { Info( __func__, FACILITY_PLUGIN, tech_id, LOG_ERR, "'%s': Unable to queue plugin import", tech_id );
       Dls_plugin_send_running_status ( tech_id, "Unable to queue plugin import" );
       g_free ( task->tech_id );
       g_free ( task );
     }
  }
/******************************************************************************************************************************/
/* Dls_Reload_un_plugin: Wipe un .so et recharge completement un plugin                                                       */
/* Entrée: le tech_id associé                                                                                                 */
/* Sortie: Néant                                                                                                              */
/******************************************************************************************************************************/
 void Dls_Reload_un_plugin ( gchar *tech_id )
  { Info( __func__, FACILITY_PLUGIN, tech_id, LOG_INFO, "Starting reload of plugin '%s'", tech_id );
    Dls_queue_import ( Agent_vars->Thread_import_plugin_pool, tech_id, TRUE );
  }
/******************************************************************************************************************************/
/* Dls_Reload_un_plugin_by_array: Import un DLS par array                                                                     */
/* Entrée: les parametres du tableau                                                                                          */
/* Sortie: Néant                                                                                                              */
/******************************************************************************************************************************/
 static void Dls_Importer_un_plugin_by_array ( JsonArray *array, guint index, JsonNode *element, gpointer user_data )
  { Dls_queue_import ( user_data, Json_get_string ( element, "tech_id" ), FALSE ); }
/******************************************************************************************************************************/
/* Dls_Importer_plugins: Importe tous les plugins depuis l'API                                                                */
/* Entrée: Rien                                                                                                               */
/* Sortie: Rien                                                                                                               */
/******************************************************************************************************************************/
 void Dls_Importer_plugins ( void )
  { JsonNode *api_result = Http_Post_to_global_API ( Agent, "/run/dls/plugins", NULL );
    if (api_result == NULL || Json_get_int ( api_result, "http_code" ) != 200)
     { Info( __func__, FACILITY_PLUGIN, NULL, LOG_ERR, "API Request for /run/dls/plugins failed. No plugin loaded." );
       Json_unref ( api_result );
       return;
     }
    Info( __func__, FACILITY_PLUGIN, NULL, LOG_INFO, "Loading %d plugins.", Json_get_int ( api_result, "nbr_plugins" ) );

    struct ABLS_RUN_POOL *pool = Run_thread_pool_init ( "dls_import_startup", Dls_Importer_un_plugin, NULL,
                                                        2*g_get_num_processors(), 0 );
    if (!pool)
     { Info( __func__, FACILITY_PLUGIN, NULL, LOG_ERR, "Unable to create initial plugin import pool." );
       Json_unref ( api_result );
       return;
     }
    Json_foreach_array_element ( api_result, "plugins", Dls_Importer_un_plugin_by_array, pool );
    Run_thread_pool_end ( pool, TRUE );
    Dls_plugins_remap_all_alias();                                                            /* Remap global at full startup */
    Dls_plugin_publish_all_running_status ();                                       /* Met a jour tous les status des plugins */
    Json_unref ( api_result );
  }
/******************************************************************************************************************************/
/* Decharger_un_plugin: Decharge un plugin DLS                                                                                */
/* Entrée: le tech_id                                                                                                         */
/* Sortie: Rien. Si c'est SYS, les raccourcis Agent_vars->sys_* sont remis à NULL avant libération de ses bits              */
/******************************************************************************************************************************/
 void Dls_Decharger_un_plugin ( gchar *tech_id )
  { struct DLS_PLUGIN *plugin = Dls_take_plugin_by_tech_id( tech_id );
    if (!plugin) { Info( __func__, FACILITY_PLUGIN, tech_id, LOG_ERR, "'%s': Plugin not found.", tech_id ); return; }

    if (!strcasecmp ( plugin->tech_id, "SYS" )) Dls_sys_bits_reset();
    Dls_plugins_remap_all_alias();                     /*  Démapper les bits du plugin utilisés dans ceux qui tournent encore */
    Dls_plugin_publish_all_running_status ();                           /* Les plugins dépendants peuvent devenir Not mapped */
    Dls_Monitor_stop ( plugin );
    Dls_foreach_plugins_with_wr_lock ( Dls_Monitor_clear, NULL );            /* Plus aucune table ne doit référencer ses bits */

    Dls_Save_Data_to_API ( plugin );                                              /* Sauvegarde les valeurs des bits internes */
    gboolean unloaded = TRUE;
    if (plugin->handle && dlclose( plugin->handle ))
     { const gchar *error = dlerror();
       Info( __func__, FACILITY_PLUGIN, plugin->tech_id, LOG_NOTICE, "dlclose error '%s' for '%s' (%s)",
             error, plugin->tech_id, plugin->shortname );
       Dls_plugin_send_running_status ( plugin->tech_id, "dlclose failed: %s", error );
       unloaded = FALSE;
     }

    if (plugin->Dls_data_CI)       g_slist_free_full ( plugin->Dls_data_CI, (GDestroyNotify) g_free );
    if (plugin->Dls_data_CH)       g_slist_free_full ( plugin->Dls_data_CH, (GDestroyNotify) g_free );
    if (plugin->Dls_data_DI)       g_slist_free_full ( plugin->Dls_data_DI, (GDestroyNotify) g_free );
    if (plugin->Dls_data_TRIGGER)  g_slist_free_full ( plugin->Dls_data_TRIGGER, (GDestroyNotify) g_free );
    if (plugin->Dls_data_DO)       g_slist_free_full ( plugin->Dls_data_DO, (GDestroyNotify) g_free );
    if (plugin->Dls_data_AI)       g_slist_free_full ( plugin->Dls_data_AI, (GDestroyNotify) g_free );
    if (plugin->Dls_data_AO)       g_slist_free_full ( plugin->Dls_data_AO, (GDestroyNotify) g_free );
    if (plugin->Dls_data_BI)       g_slist_free_full ( plugin->Dls_data_BI, (GDestroyNotify) g_free );
    if (plugin->Dls_data_MONO)     g_slist_free_full ( plugin->Dls_data_MONO, (GDestroyNotify) g_free );
    if (plugin->Dls_data_REGISTRE) g_slist_free_full ( plugin->Dls_data_REGISTRE, (GDestroyNotify) g_free );
    if (plugin->Dls_data_TEMPO)    g_slist_free_full ( plugin->Dls_data_TEMPO, (GDestroyNotify) g_free );
    if (plugin->Dls_data_HORLOGE)  g_slist_free_full ( plugin->Dls_data_HORLOGE, (GDestroyNotify) g_free );
    if (plugin->Dls_data_WATCHDOG) g_slist_free_full ( plugin->Dls_data_WATCHDOG, (GDestroyNotify) g_free );
    if (plugin->Dls_data_VISUEL)   g_slist_free_full ( plugin->Dls_data_VISUEL, (GDestroyNotify) g_free );
    if (plugin->Agent_IO_COMMs)    g_slist_free(plugin->Agent_IO_COMMs);
    if (plugin->Agent_tech_ids)    g_slist_free_full ( plugin->Agent_tech_ids, (GDestroyNotify) g_free );
    Dls_data_MESSAGE_free_all ( plugin );
    if (unloaded) Dls_plugin_send_running_status ( plugin->tech_id, "unloaded" );

                                                                             /* Destruction de l'entete associé dans la GList */
    Info( __func__, FACILITY_PLUGIN, plugin->tech_id, LOG_INFO, "plugin '%s' unloaded (%s)", plugin->tech_id, plugin->name );
    g_free( plugin );
  }
/******************************************************************************************************************************/
/* Decharger_plugins: Decharge tous les plugins DLS                                                                           */
/* Entrée: Rien                                                                                                               */
/* Sortie: Rien                                                                                                               */
/******************************************************************************************************************************/
 void Dls_Decharger_plugins ( void )
  { while(Agent_vars->Dls_plugins)                                                                /* Liberation mémoire des modules */
     { struct DLS_PLUGIN *plugin = Agent_vars->Dls_plugins->data;
       Dls_Decharger_un_plugin ( plugin->tech_id );
     }
  }
/******************************************************************************************************************************/
/* Activer_plugin_by_id: Active ou non un plugin by id                                                                        */
/* Entrée: l'ID du plugin                                                                                                     */
/* Sortie: Rien                                                                                                               */
/******************************************************************************************************************************/
 void Dls_Acquitter_plugin ( gchar *tech_id )
  { if (!tech_id)
     { Info( __func__, FACILITY_PLUGIN, NULL, LOG_ERR, "tech_id is null.");
       return;
     }
    struct DLS_PLUGIN *plugin = Dls_plugin_get_with_lock ( tech_id );
    if (!plugin)
     { Info( __func__, FACILITY_PLUGIN, tech_id, LOG_ERR, "Plugin '%s' not found", tech_id );
       return;
     }

    Info( __func__, FACILITY_PLUGIN, plugin->tech_id, LOG_NOTICE, "'%s' acquitté ('%s')", plugin->tech_id, plugin->shortname );
    struct DLS_DI *bit = Dls_data_DI_lookup ( plugin->tech_id, "OSYN_ACQUIT" );
    Dls_data_DI_set_pulse ( plugin, bit );
    Dls_plugin_unlock();
  }
/*----------------------------------------------------------------------------------------------------------------------------*/
