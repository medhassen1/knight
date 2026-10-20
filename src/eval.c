#include "eval.h"
#include "eval_classic.h"

static EvalMode mode = EVAL_FULL;

void eval_set_mode(EvalMode m) { mode = m; }
EvalMode eval_get_mode(void) { return mode; }

void eval_init(void) {}

int evaluate(const Position *p) { return evaluate_classic(p); }
