/******************************************************************************************************************************/
/* ABLS-AGENT-DLS/src/The_dls_TRIGGER.c        Gestion des impulsions des triggers DLS                                        */
/* Projet Abls-Habitat version 4.7       Gestion d'habitat                                                20.12.2026 10:54:12 */
/* Auteur: LEFEVRE Sebastien                                                                                                  */
/******************************************************************************************************************************/
/*
 * The_dls_TRIGGER.c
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
/* Dls_data_TRIGGER_create_by_array: Crée un trigger appartenant au plugin                                                    */
/* Entrées: l'élément JSON et le plugin propriétaire                                                                          */
/* Sortie: néant                                                                                                              */
/******************************************************************************************************************************/
 void Dls_data_TRIGGER_create_by_array ( JsonArray *array, guint index, JsonNode *element, gpointer user_data )
  { struct DLS_PLUGIN *plugin = user_data;
    gchar *tech_id  = Json_get_string ( element, "tech_id" );
    gchar *acronyme = Json_get_string ( element, "acronyme" );
    gchar *libelle  = Json_get_string ( element, "libelle" );
    if (!(tech_id && acronyme && libelle))
     { Info ( __func__, "dls", plugin->tech_id, LOG_ERR, "Incomplete TRIGGER definition" );
       return;
     }
    struct DLS_TRIGGER *bit = g_try_malloc0 ( sizeof *bit );
    if (!bit)
     { Info ( __func__, "dls", tech_id, LOG_ERR, "Memory error for '%s:%s'", tech_id, acronyme );
       return;
     }
    g_strlcpy ( bit->tech_id, tech_id, sizeof bit->tech_id );
    g_strlcpy ( bit->acronyme, acronyme, sizeof bit->acronyme );
    g_strlcpy ( bit->libelle, libelle, sizeof bit->libelle );
    plugin->Dls_data_TRIGGER = g_slist_prepend ( plugin->Dls_data_TRIGGER, bit );
    Info ( __func__, "dls", tech_id, LOG_INFO, "Create DLS_TRIGGER '%s:%s' (%s)", tech_id, acronyme, libelle );
  }

/******************************************************************************************************************************/
/* Dls_data_TRIGGER_lookup: Recherche un trigger parmi les plugins                                                           */
/* Entrées: le tech_id et l'acronyme                                                                                          */
/* Sortie: le trigger trouvé, ou NULL                                                                                         */
/******************************************************************************************************************************/
 struct DLS_TRIGGER *Dls_data_TRIGGER_lookup ( gchar *tech_id, gchar *acronyme )
  { if (!(tech_id && acronyme)) return NULL;
    for (GSList *plugins = Agent_vars->Dls_plugins; plugins; plugins = plugins->next)
     { struct DLS_PLUGIN *plugin = plugins->data;
       if (strcasecmp ( plugin->tech_id, tech_id )) continue;
       for (GSList *liste = plugin->Dls_data_TRIGGER; liste; liste = liste->next)
        { struct DLS_TRIGGER *bit = liste->data;
          if (!strcasecmp ( bit->acronyme, acronyme )) return bit;
        }
     }
    return NULL;
  }

/******************************************************************************************************************************/
/* Dls_data_TRIGGER_get: Lit l'impulsion active du trigger                                                                    */
/* Entrée: le trigger                                                                                                         */
/* Sortie: TRUE si une impulsion est active                                                                                   */
/******************************************************************************************************************************/
 gboolean Dls_data_TRIGGER_get ( struct DLS_TRIGGER *bit )
  { return bit && bit->active;
  }

/******************************************************************************************************************************/
/* Dls_data_TRIGGER_set_pulse: Enregistre une demande à appliquer au début du prochain tour global                            */
/* Entrées: le plugin demandeur et le trigger                                                                                 */
/* Sortie: néant                                                                                                              */
/******************************************************************************************************************************/
 void Dls_data_TRIGGER_set_pulse ( struct DLS_PLUGIN *plugin, struct DLS_TRIGGER *bit )
  { if (bit) bit->next_active = TRUE;
  }

/******************************************************************************************************************************/
/* Dls_data_TRIGGER_apply: Publie les impulsions du module sur front montant, avant exécution des modules                      */
/* Entrée: le plugin propriétaire                                                                                             */
/* Sortie: néant                                                                                                              */
/******************************************************************************************************************************/
 void Dls_data_TRIGGER_apply ( struct DLS_PLUGIN *plugin )
  { for (GSList *liste = plugin->Dls_data_TRIGGER; liste; liste = liste->next)
     { struct DLS_TRIGGER *bit = liste->data;
       bit->active = bit->next_active && !bit->previous_next_active;
       bit->previous_next_active = bit->next_active;
       bit->next_active = FALSE;
     }
  }
