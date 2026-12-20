#include "dls.h"

struct ABLS_AGENT *Agent;
struct DLS_VARS *Agent_vars;

int main ( void )
 { struct DLS_TRIGGER trigger = {0};
   struct DLS_TRIGGER other = {0};
   GSList own = { .data = &trigger };
   GSList other_list = { .data = &other };
   struct DLS_PLUGIN owner = { .Dls_data_TRIGGER = &own };
   struct DLS_PLUGIN producer = { .Dls_data_TRIGGER = &other_list };
   struct DLS_PLUGIN another_producer = {0};

   g_assert_false ( Dls_data_TRIGGER_get ( &trigger ) );
   Dls_data_TRIGGER_set_pulse ( &producer, &trigger );
   g_assert_true ( Dls_data_TRIGGER_get ( &trigger ) );
   Dls_data_TRIGGER_set_pulse ( &another_producer, &trigger );
   Dls_data_TRIGGER_reset ( &producer );
   g_assert_true ( Dls_data_TRIGGER_get ( &trigger ) );
   Dls_data_TRIGGER_reset ( &owner );
   g_assert_false ( Dls_data_TRIGGER_get ( &trigger ) );
   Dls_data_TRIGGER_reset ( &owner );
   g_assert_false ( Dls_data_TRIGGER_get ( &trigger ) );

   Dls_data_TRIGGER_set_pulse ( &producer, &trigger );
   g_assert_true ( Dls_data_TRIGGER_get ( &trigger ) );
   Dls_data_TRIGGER_reset ( &owner );
   Dls_data_TRIGGER_set_pulse ( &producer, &trigger );
   g_assert_true ( Dls_data_TRIGGER_get ( &trigger ) );
   Dls_data_TRIGGER_reset ( &owner );
   g_assert_false ( Dls_data_TRIGGER_get ( &trigger ) );
   return 0;
 }
