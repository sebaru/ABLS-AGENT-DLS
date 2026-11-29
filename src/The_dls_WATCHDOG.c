/******************************************************************************************************************************/
/* ABLS-AGENT-DLS/src/The_dls_WATCHDOG.c        Déclaration des fonctions pour la gestion des temporisations                            */
/* Projet Abls-Habitat version 4.7       Gestion d'habitat                                                25.03.2019 14:16:22 */
/* Auteur: LEFEVRE Sebastien                                                                                                  */
/******************************************************************************************************************************/
/*
 * The_dls_WATCHDOG.c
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

 #include "dls.h"

/******************************************************************************************************************************/
/* Dls_data_WATCHDOG_create_by_array : Création d'un WATCHDOG pour le plugin                                                  */
/* Entrée : l'acronyme, le tech_id et le pointeur de raccourci                                                                */
/******************************************************************************************************************************/
 void Dls_data_WATCHDOG_create_by_array ( JsonArray *array, guint index, JsonNode *element, gpointer user_data )
  { struct DLS_PLUGIN *plugin = user_data;
    gchar *tech_id  = Json_get_string ( element, "tech_id" );
    gchar *acronyme = Json_get_string ( element, "acronyme" );
    struct DLS_WATCHDOG *bit = g_try_malloc0 ( sizeof(struct DLS_WATCHDOG) );
    if (!bit)
    { Info( __func__, "dls", plugin->tech_id, LOG_ERR, "Memory error for '%s:%s'", tech_id, acronyme );
       return;
     }
    g_snprintf( bit->tech_id,  sizeof(bit->tech_id),  "%s", tech_id );
    g_snprintf( bit->acronyme, sizeof(bit->acronyme), "%s", acronyme );
    g_snprintf( bit->libelle,  sizeof(bit->libelle),  "%s", Json_get_string ( element, "libelle" ) );
    gint restant = Json_get_int ( element, "restant" );                      /* Restauration du décompte sauvegardé par l'API */
    if (restant > 0) bit->top = Agent_get_top ( Agent ) + restant;
    bit->etat = Json_get_bool ( element, "etat" ); /* Mémoire du front montant */
    plugin->Dls_data_WATCHDOG = g_slist_prepend ( plugin->Dls_data_WATCHDOG, bit );
    Info( __func__, "dls", plugin->tech_id, LOG_INFO,
          "Create bit DLS_WATCHDOG '%s:%s' (%s), restant=%d, etat=%d", bit->tech_id, bit->acronyme, bit->libelle, restant, bit->etat );
  }
/******************************************************************************************************************************/
/* Dls_data_WATCHDOG_lookup: Recherche un WATCHDOG dans les plugins DLS                                                       */
/* Entrée: le tech_id, l'acronyme                                                                                             */
/* Sortie : Néant                                                                                                             */
/******************************************************************************************************************************/
 struct DLS_WATCHDOG *Dls_data_WATCHDOG_lookup ( gchar *tech_id, gchar *acronyme )
  { if (!(tech_id && acronyme)) return(NULL);
    GSList *plugins = Agent_vars->Dls_plugins;
    while (plugins)
     { struct DLS_PLUGIN *plugin = plugins->data;
       if (!strcasecmp( plugin->tech_id, tech_id ))
        { GSList *liste = plugin->Dls_data_WATCHDOG;
          while (liste)
           { struct DLS_WATCHDOG *bit = liste->data;
             if ( !strcasecmp ( bit->acronyme, acronyme ) ) return(bit);
             liste = g_slist_next(liste);
           }
        }
       plugins = g_slist_next(plugins);
     }
    return(NULL);
  }
/******************************************************************************************************************************/
/* Dls_data_WATCHDOG_arm: Relance le compte à rebours du watchdog                                                             */
/* Sortie : Néant                                                                                                             */
/******************************************************************************************************************************/
 static void Dls_data_WATCHDOG_arm ( struct DLS_PLUGIN *plugin, struct DLS_WATCHDOG *bit, gint consigne )
  { if (!bit) return;
    bit->top = Agent_get_top ( Agent ) + consigne;
    Info( __func__, "dls", bit->tech_id, LOG_DEBUG,
              "ligne %04d: Changing DLS_WATCHDOG '%s:%s'=%d",
              (plugin ? plugin->num_ligne : -1), bit->tech_id, bit->acronyme, consigne );
    if (plugin) Dls_Monitor_mark ( plugin, DLS_MONITOR_WATCHDOG, bit );
    else        Dls_Monitor_mark_by_tech_id ( DLS_MONITOR_WATCHDOG, bit->tech_id, bit );
    Agent_vars->audit_bit_interne_par_min++;
  }
/******************************************************************************************************************************/
/* Dls_data_WATCHDOG_set: Accumule une demande de watchdog pour le cycle DLS                                                  */
/* Sortie : Néant                                                                                                             */
/******************************************************************************************************************************/
 void Dls_data_WATCHDOG_set ( struct DLS_PLUGIN *plugin, struct DLS_WATCHDOG *bit, gboolean new_etat, gint consigne )
  { if (!bit) return;
    if (new_etat)
     { bit->next_etat = TRUE;
       bit->next_consigne = consigne;
     }
  }
/******************************************************************************************************************************/
/* Dls_data_WATCHDOG_apply: Applique les demandes accumulées sur les watchdogs du plugin, en fin de cycle DLS                 */
/* Sortie : Néant                                                                                                             */
/******************************************************************************************************************************/
 void Dls_data_WATCHDOG_apply ( struct DLS_PLUGIN *plugin )
  { if (!plugin) return;
    GSList *liste = plugin->Dls_data_WATCHDOG;
    while ( liste )
     { struct DLS_WATCHDOG *bit = liste->data;
       if (bit->next_etat && !bit->etat) Dls_data_WATCHDOG_arm ( plugin, bit, bit->next_consigne );
       bit->etat      = bit->next_etat;
       bit->next_etat = FALSE;
       liste = g_slist_next(liste);
     }
  }
/******************************************************************************************************************************/
/* Dls_data_WATCHDOG_get: Remonte l'etat d'un watchdog                                                                        */
/* Sortie : TRUE sur le watchdog est en decompte, 0 sinon                                                                     */
/******************************************************************************************************************************/
 gboolean Dls_data_WATCHDOG_get ( struct DLS_WATCHDOG *bit )
  { if (!bit) return(FALSE);
    return( (Agent_get_top ( Agent ) < bit->top ? TRUE : FALSE) ); /* False = Compteur échu */
  }
/******************************************************************************************************************************/
/* Dls_data_WATCHDOG_get_time: Renvoie le temps de decompte restant du watchdog                                               */
/* Sortie : TRUE sur le boolean est UP                                                                                        */
/******************************************************************************************************************************/
 gint Dls_data_WATCHDOG_get_time ( struct DLS_WATCHDOG *bit )
  { if (!bit) return(0);
    return( (Agent_get_top ( Agent ) < bit->top ? (bit->top - Agent_get_top ( Agent )) : 0) );
  }
/******************************************************************************************************************************/
/* Dls_data_WATCHDOG_set_from_thread_watchdog: Positionne un watchdog dans DLS depuis un watchdog 'thread'                    */
/* Entrées: la structure JSON                                                                                                 */
/* Sortie : TRUE si OK, sinon FALSE                                                                                           */
/******************************************************************************************************************************/
 gboolean Dls_data_WATCHDOG_set_from_thread_watchdog ( JsonNode *request )
  { if (!Json_has_member ( request, "agent_tech_id" ))
     { Info( __func__, "mqtt", "local", LOG_ERR, "SET_WATCHDOG: missing agent_tech_id" );  return(FALSE); }
    if (!Json_has_member ( request, "agent_acronyme" ) )
     { Info( __func__, "mqtt", "local", LOG_ERR, "SET_WATCHDOG: missing agent_acronyme" ); return(FALSE); }
    if (!Json_has_member ( request, "consigne" ) )
     { Info( __func__, "mqtt", "local", LOG_ERR, "SET_WATCHDOG: missing consigne" );        return(FALSE); }

    gchar *agent_tech_id  = Json_get_string ( request, "agent_tech_id" );
    gchar *agent_acronyme = Json_get_string ( request, "agent_acronyme" );
    gint consigne          = Json_get_int ( request, "consigne" );
    Info( __func__, "mqtt", "local", LOG_INFO, "SET_WATCHDOG for: '%s:%s'=%d",
          agent_tech_id, agent_acronyme, consigne );
    struct DLS_WATCHDOG *bit = Dls_data_WATCHDOG_lookup ( agent_tech_id, agent_acronyme );
    if (bit) Dls_data_WATCHDOG_arm ( NULL, bit, consigne );
    return(TRUE);
  }
/******************************************************************************************************************************/
/* Dls_all_WATCHDOG_to_json: Transforme tous les watchdogs en JSON pour sauvegarde de leur décompte et de leur etat            */
/* Entrée: target                                                                                                             */
/* Sortie: néant                                                                                                              */
/******************************************************************************************************************************/
 void Dls_all_WATCHDOG_to_json ( gpointer array, struct DLS_PLUGIN *plugin )
  { JsonArray *RootArray = array;
    GSList *liste = plugin->Dls_data_WATCHDOG;
    while ( liste )
     { struct DLS_WATCHDOG *bit = liste->data;
       JsonNode *element = Json_create();
       Json_add_string ( element, "tech_id",  bit->tech_id );
       Json_add_string ( element, "acronyme", bit->acronyme );
       Json_add_int    ( element, "restant",  Dls_data_WATCHDOG_get_time ( bit ) );
       Json_add_bool   ( element, "etat",     bit->etat );
       Json_array_add_element ( RootArray, element );
       liste = g_slist_next(liste);
     }
  }
/*----------------------------------------------------------------------------------------------------------------------------*/
