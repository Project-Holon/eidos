/*
 * sdk/mod_rule/run.c -- an event's rules, one after another.
 */

#include "rule.h"

/* ------------------------------------------------------------------ */
/* The registry                                                       */
/* ------------------------------------------------------------------ */

/*
 * The handler the dispatch holds for an event with rules.  The event's
 * kind is in the payload's header, so one handler serves every event.
 */
int rule_handler(void *mod_state, BwEvent *event)
{
    (void)mod_state;
    if (event == NULL) {
        return BW_EVENT_CONTINUE;
    }
    return bw_mod_rule_run(event->kind, event);
}

/* Run one rule.  Returns 1 when the rule refused. */
static int run_rule(BwRule *rule, BwEvent *event)
{
    BwRuleVm vm;
    u32 i;
    int failed = 0;

    /* An answer is its asker's: a rule sees its own mod's answers only
     * (the tags are each mod's own numbers). */
    if (rule->kind == BW_EVENT_CONFIRM_DONE &&
        strcmp(bw_mod_message_answer_owner(), rule->ns) != 0) {
        return 0;
    }
    /* An event for one mod (battle.code: its own move's, ability's or
     * item's code) runs that mod's rules only. */
    if (bw_mod_event_target_ns() != NULL && strcmp(bw_mod_event_target_ns(), rule->ns) != 0) {
        return 0;
    }
    if (rule->api < bw_mod_event_api()) {
        return 0;       /* (its mod was made before this event came from here) */
    }
    vm.rule = rule;
    vm.event = event;
    vm.owner = rule->ns[0] != '\0' ? rule_owner_get(rule->ns) : NULL;
    vm.steps = 0;
    vm.budget = 0;
    vm.refused = 0;

    /* The cells are read before the rule looks at them: the load happens
     * at bind time, and this is the backstop for a rule bound without
     * one. */
    if (vm.owner != NULL && rule->uses_cells) {
        rule_cells_load(vm.owner);
    }

    for (i = 0; i < rule->guard_count; i++) {
        BwRuleValue v;

        if (rule_eval_node(&vm, rule->guards[i], &v) != 0) {
            failed = 1;
            break;
        }
        if (!value_truth(&v)) {
            return 0;   /* a guard that is false stops the rule */
        }
    }
    if (failed && !vm.budget) {
        rule_runtime_problem(&vm, "the guard could not be read");
        return 0;
    }
    for (i = 0; i < rule->action_count && !vm.budget; i++) {
        if (vm_step(&vm) != 0) {
            break;
        }
        if (rule_do_action(&vm, &rule->actions[i]) != 0) {
            failed = 1;
            break;
        }
    }
    if (vm.budget) {
        /* The rule stops for this firing, and it does not refuse
         * (the language document, section 4). */
        if (!rule->budget_reported) {
            rule->budget_reported = 1;
            rule_report(rule->label, rule->name, 0,
                        "the rule reached the step budget of %u steps and "
                        "stopped", (unsigned int)BW_RULE_STEPS_MAX);
        }
        return 0;
    }
    if (failed) {
        rule_runtime_problem(&vm, "an action could not be carried out");
        return 0;
    }
    return vm.refused;
}

/* Run the rules of an event, in the order they were bound. */
int bw_mod_rule_run(u32 kind, BwEvent *event)
{
    u32 i;
    int refused = 0;

    for (i = 0; i < g_rule_count; i++) {
        if (g_rule_lists[i]->kind != kind) {
            continue;
        }
        if (run_rule(g_rule_lists[i], event)) {
            refused = 1;
        }
    }
    return refused;
}

int bw_rule_condition_holds(void *condition, BwEvent *event)
{
    BwRule *rule = (BwRule *)condition;
    BwRuleVm vm;
    BwRuleValue v;

    if (rule == NULL) {
        return 1;
    }
    memset(&vm, 0, sizeof vm);
    vm.rule = rule;
    vm.event = event;
    vm.owner = rule->ns[0] != '\0' ? rule_owner_get(rule->ns) : NULL;
    if (vm.owner != NULL && rule->uses_cells) {
        rule_cells_load(vm.owner);
    }
    if (rule_eval_node(&vm, rule->guards[0], &v) != 0) {
        rule_runtime_problem(&vm, vm.budget ? "the condition is too long to work out" : "the condition could not be read");
        return 0;
    }
    return value_truth(&v);
}
