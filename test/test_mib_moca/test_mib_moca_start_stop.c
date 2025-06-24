/****************************************************************************
**
** SPDX-License-Identifier: BSD-2-Clause-Patent
**
** SPDX-FileCopyrightText: Copyright (c) 2022 SoftAtHome
**
** Redistribution and use in source and binary forms, with or
** without modification, are permitted provided that the following
** conditions are met:
**
** 1. Redistributions of source code must retain the above copyright
** notice, this list of conditions and the following disclaimer.
**
** 2. Redistributions in binary form must reproduce the above
** copyright notice, this list of conditions and the following
** disclaimer in the documentation and/or other materials provided
** with the distribution.
**
** Subject to the terms and conditions of this license, each
** copyright holder and contributor hereby grants to those receiving
** rights under this license a perpetual, worldwide, non-exclusive,
** no-charge, royalty-free, irrevocable (except for failure to
** satisfy the conditions of this license) patent license to make,
** have made, use, offer to sell, sell, import, and otherwise
** transfer this software, where such license applies only to those
** patent claims, already acquired or hereafter acquired, licensable
** by such copyright holder or contributor that are necessarily
** infringed by:
**
** (a) their Contribution(s) (the licensed copyrights of copyright
** holders and non-copyrightable additions of contributors, in
** source or binary form) alone; or
**
** (b) combination of their Contribution(s) with the work of
** authorship to which such Contribution(s) was added by such
** copyright holder or contributor, if, at the time the Contribution
** is added, such addition causes such combination to be necessarily
** infringed. The patent license shall not apply to any other
** combinations which include the Contribution.
**
** Except as expressly stated above, no rights or licenses from any
** copyright holder or contributor is granted under this license,
** whether expressly, by implication, estoppel or otherwise.
**
** DISCLAIMER
**
** THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND
** CONTRIBUTORS "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES,
** INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
** MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
** DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDERS OR
** CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
** SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
** LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF
** USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED
** AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
** LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN
** ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
** POSSIBILITY OF SUCH DAMAGE.
**
****************************************************************************/
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <setjmp.h>
#include <stdarg.h>
#include <cmocka.h>

#include <amxc/amxc.h>
#include <amxp/amxp.h>
#include <amxd/amxd_dm.h>
#include <amxd/amxd_object.h>
#include <amxd/amxd_transaction.h>
#include <amxb/amxb.h>
#include <amxo/amxo.h>
#include <netmodel/client.h>

#include "mib_moca.h"

#include "test_mib_moca_start_stop.h"
#include "dummy_be.h"

#define GET_UINT16(a, n) amxc_var_dyncast(uint16_t, n == NULL ? a : GET_ARG(a, n))

static amxb_bus_ctx_t* bus_ctx = NULL;
static amxc_var_t flags;

static bool test_flag_is_set(const char* flag) {
    return amxc_var_get_key(&flags, flag, AMXC_VAR_FLAG_DEFAULT) != NULL;
}

#define assert_flag_is_set(flag) do { \
        assert_true(test_flag_is_set(flag)); \
} while(0);

#define assert_flag_is_not_set(flag) do { \
        assert_false(test_flag_is_set(flag)); \
} while(0);


static void handle_events(void) {
    printf("Handling events ");
    while(amxp_signal_read() == 0) {
        printf(".");
    }
    printf("\n");
}

static amxd_status_t _setFlag(UNUSED amxd_object_t* object,
                              UNUSED amxd_function_t* func,
                              amxc_var_t* args,
                              UNUSED amxc_var_t* ret) {
    amxc_string_t str;
    amxc_var_t var_list;

    amxc_var_init(&var_list);
    amxc_string_init(&str, 0);
    amxc_string_set(&str, GET_CHAR(args, "flag"));
    amxc_string_ssv_to_var(&str, &var_list, NULL);

    amxc_var_for_each(var, &var_list) {
        const char* flag = amxc_var_constcast(cstring_t, var);
        printf("Add flag %s\n", flag);
        amxc_var_add_key(cstring_t, &flags, flag, "something");
    }

    amxc_var_clean(&var_list);
    amxc_string_clean(&str);
    return amxd_status_ok;
}

static amxd_status_t _clearFlag(UNUSED amxd_object_t* object,
                                UNUSED amxd_function_t* func,
                                UNUSED amxc_var_t* args,
                                UNUSED amxc_var_t* ret) {
    amxc_string_t str;
    amxc_var_t var_list;

    amxc_var_init(&var_list);
    amxc_string_init(&str, 0);
    amxc_string_set(&str, GET_CHAR(args, "flag"));
    amxc_string_ssv_to_var(&str, &var_list, NULL);

    amxc_var_for_each(var, &var_list) {
        amxc_var_t* var2 = amxc_var_take_key(&flags, amxc_var_constcast(cstring_t, var));
        amxc_var_delete(&var2);
    }

    amxc_var_clean(&var_list);
    amxc_string_clean(&str);

    return amxd_status_ok;
}

int test_setup(UNUSED void** state) {
    amxo_parser_t* parser = NULL;

    amxc_var_init(&flags);
    amxc_var_set_type(&flags, AMXC_VAR_ID_HTABLE);

    assert_int_equal(test_register_dummy_be(), 0);
    assert_int_equal(amxb_connect(&bus_ctx, "dummy:/tmp/dummy.sock"), 0);

    parser = test_get_parser();
    amxo_resolver_ftab_add(parser, "setFlag", AMXO_FUNC(_setFlag));
    amxo_resolver_ftab_add(parser, "clearFlag", AMXO_FUNC(_clearFlag));

    assert_int_equal(test_load_dummy_remote("moca.odl"), 0);
    assert_int_equal(test_load_dummy_remote("netmodel.odl"), 0);

    assert_true(netmodel_initialize());

    return 0;
}

int test_teardown(UNUSED void** state) {
    amxb_disconnect(bus_ctx);
    amxb_free(&bus_ctx);
    assert_int_equal(test_unregister_dummy_be(), 0);
    netmodel_cleanup();

    amxc_var_clean(&flags);

    return 0;
}

void test_can_start_mib(UNUSED void** state) {
    amxc_var_t data;
    amxd_object_t* moca = NULL;
    amxd_object_t* netmodel = NULL;
    amxc_var_t params;
    amxd_trans_t trans;

    moca = amxd_dm_findf(test_get_dm(), "MoCA.Interface.MOCA0.");
    assert_non_null(moca);
    netmodel = amxd_dm_findf(test_get_dm(), "NetModel.Intf.mocaIntf-MOCA0.");
    assert_non_null(netmodel);

    // check initial values
    amxc_var_init(&params);
    assert_int_equal(amxd_object_get_params(netmodel, &params, amxd_dm_access_protected), 0);
    assert_string_equal(GET_CHAR(&params, "MACAddress"), "");
    assert_int_equal(GET_INT32(&params, "MaxBitRateEnabled"), 0);
    assert_flag_is_not_set("upstream");

    // init mib
    amxc_var_init(&data);
    amxc_var_set_type(&data, AMXC_VAR_ID_HTABLE);
    amxc_var_add_key(cstring_t, &data, "object", "NetModel.Intf.mocaIntf-MOCA0.");
    amxc_var_add_key(cstring_t, &data, "path", "NetModel.Intf.1.");
    mib_added(NULL, &data, NULL);

    // make sure values are synced
    assert_int_equal(amxd_object_get_params(netmodel, &params, amxd_dm_access_protected), 0);
    assert_string_equal(GET_CHAR(&params, "MACAddress"), "11:22:33:44:55:66");
    assert_int_equal(GET_INT32(&params, "MaxBitRateEnabled"), 2500);
    assert_flag_is_set("upstream");

    // change values in MoCA and verify that the NetModel values are synced
    amxd_trans_init(&trans);
    amxd_trans_select_object(&trans, moca);
    amxd_trans_set_value(cstring_t, &trans, "MACAddress", "77:88:99:AA:BB:CC");
    amxd_trans_set_value(int32_t, &trans, "MaxBitRate", 1000);
    assert_int_equal(amxd_trans_apply(&trans, test_get_dm()), 0);
    amxd_trans_clean(&trans);
    handle_events();
    assert_int_equal(amxd_object_get_params(netmodel, &params, amxd_dm_access_protected), 0);
    assert_string_equal(GET_CHAR(&params, "MACAddress"), "77:88:99:AA:BB:CC");
    assert_int_equal(GET_INT32(&params, "MaxBitRateEnabled"), 1000);

    // add moca-up flag
    amxd_trans_init(&trans);
    amxd_trans_select_object(&trans, moca);
    amxd_trans_set_value(cstring_t, &trans, "Status", "Up");
    assert_int_equal(amxd_trans_apply(&trans, test_get_dm()), 0);
    amxd_trans_clean(&trans);
    handle_events();
    assert_true(test_flag_is_set("moca-up"));

    // remove moca-up flag
    amxd_trans_init(&trans);
    amxd_trans_select_object(&trans, moca);
    amxd_trans_set_value(cstring_t, &trans, "Status", "Down");
    assert_int_equal(amxd_trans_apply(&trans, test_get_dm()), 0);
    amxd_trans_clean(&trans);
    handle_events();
    assert_false(test_flag_is_set("moca-up"));

//cleanup:
    amxc_var_clean(&data);
    amxc_var_clean(&params);
}

void test_upstream_flag_is_set_and_cleared(UNUSED void** state) {
    amxd_trans_t trans;
    amxd_dm_t* dm = test_get_dm();
    amxd_object_t* intf = NULL;

    assert_flag_is_set("upstream");

    intf = amxd_dm_findf(dm, "MoCA.Interface.MOCA0.");
    assert_non_null(intf);

    // step: set 'Upstream' to false
    amxd_trans_init(&trans);
    amxd_trans_select_object(&trans, intf);
    amxd_trans_set_value(bool, &trans, "Upstream", false);
    assert_int_equal(amxd_trans_apply(&trans, dm), 0);
    amxd_trans_clean(&trans);
    handle_events();
    // check: flag 'upstream' should not be set
    assert_flag_is_not_set("upstream");

    // step: set 'Upstream' to true
    amxd_trans_init(&trans);
    amxd_trans_select_object(&trans, intf);
    amxd_trans_set_value(bool, &trans, "Upstream", true);
    assert_int_equal(amxd_trans_apply(&trans, dm), 0);
    amxd_trans_clean(&trans);
    handle_events();
    // check: flag 'upstream' should be set
    assert_flag_is_set("upstream");
}

void test_netdev_flag_is_set_and_cleared(UNUSED void** state) {
    amxd_trans_t trans;
    amxd_dm_t* dm = test_get_dm();
    amxd_object_t* intf = NULL;

    intf = amxd_dm_findf(dm, "MoCA.Interface.MOCA0.");
    assert_non_null(intf);

    // step: set 'Status' to Down
    amxd_trans_init(&trans);
    amxd_trans_select_object(&trans, intf);
    amxd_trans_set_value(cstring_t, &trans, "Status", "Down");
    assert_int_equal(amxd_trans_apply(&trans, dm), 0);
    amxd_trans_clean(&trans);
    handle_events();
    // check: flag 'upstream' should be set
    assert_flag_is_set("netdev");

    // step: set 'Status' to NotPresent
    amxd_trans_init(&trans);
    amxd_trans_select_object(&trans, intf);
    amxd_trans_set_value(cstring_t, &trans, "Status", "NotPresent");
    assert_int_equal(amxd_trans_apply(&trans, dm), 0);
    amxd_trans_clean(&trans);
    handle_events();
    // check: flag 'netdev' should not be set
    assert_flag_is_not_set("netdev");
}

void test_can_stop_mib(UNUSED void** state) {
    amxc_var_t data;

    amxc_var_init(&data);
    amxc_var_set_type(&data, AMXC_VAR_ID_HTABLE);
    amxc_var_add_key(cstring_t, &data, "object", "NetModel.Intf.mocaIntf-MOCA0.");

    mib_removed(NULL, &data, NULL);

    amxc_var_clean(&data);
}
