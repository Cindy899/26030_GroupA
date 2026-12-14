/*
 * main_cli.c  -  Console driver for the Moisture Rule Compiler
 * Student : Jarwin Worquie Monboe   ID: 26233   Group: A
 *
 * Usage:
 *   ./moisture_cli                       runs the assignment demo (a) to (e)
 *   ./moisture_cli "<rule>" "<values>"   compiles and evaluates your own rule
 */
#include <stdio.h>
#include "ast.h"

#define RULE "(moisture < 35 || dry_soil == 1) && !soil_wet"
#define VALUES "moisture=32, dry_soil=0, soil_wet=0"

static void line(void) { printf("------------------------------------------------------------\n"); }

/* Compile + show everything for one rule. Returns 0 if all went well. */
static int run_rule(const char *rule, const char *values)
{
    char err[256];
    printf("Rule   : %s\n", rule);
    printf("Values : %s\n", values);

    Node *root = ast_parse(rule, err, sizeof err);
    if (!root)
    {
        printf("ERROR  : %s\n", err);
        printf("(No tree was built, nothing to free.)\n");
        return -1;
    }

    StrBuf sb;
    sb_init(&sb);

    printf("\n[a] Binary expression tree (AST):\n");
    ast_print_tree(root, &sb);
    printf("%s", sb.data);

    printf("\n[b] Traversals\n");
    sb.len = 0;
    sb.data[0] = '\0';
    ast_preorder(root, &sb);
    printf("Pre-order  : %s\n", sb.data);
    sb.len = 0;
    sb.data[0] = '\0';
    ast_inorder(root, &sb);
    printf("In-order   : %s\n", sb.data);
    sb.len = 0;
    sb.data[0] = '\0';
    ast_postorder(root, &sb);
    printf("Post-order : %s\n", sb.data);

    Env env;
    int status = 0;
    printf("\n[c] Evaluation\n");
    if (env_parse(values, &env, err, sizeof err) != 0)
    {
        printf("ERROR  : %s\n", err);
        status = -1;
    }
    else
    {
        int result, vm_result;
        if (ast_evaluate(root, &env, &result, err, sizeof err) != 0)
        {
            printf("ERROR  : %s\n", err);
            status = -1;
        }
        else
        {
            printf("Result : %d (%s) -> irrigation %s\n", result,
                   result ? "TRUE" : "FALSE", result ? "IS needed" : "is NOT needed");
            if (ast_run_vm(root, &env, &vm_result, err, sizeof err) == 0)
                printf("Stack VM gives the same answer: %d (%s)\n",
                       vm_result, vm_result == result ? "match" : "MISMATCH");
        }
    }

    printf("\n[d] Tree statistics\n");
    printf("Total nodes : %d\n", ast_count_nodes(root));
    printf("Height      : %d levels (%d edges on the longest root-to-leaf path)\n",
           ast_height(root), ast_height(root) - 1);

    printf("\nThree-address code (TAC):\n");
    sb.len = 0;
    sb.data[0] = '\0';
    ast_gen_tac(root, &env, &sb);
    printf("%s", sb.data);
    printf("\nStack VM code:\n");
    sb.len = 0;
    sb.data[0] = '\0';
    ast_gen_vm(root, &env, &sb);
    printf("%s", sb.data);

    sb_free(&sb);
    ast_destroy(root); /* give all heap memory back */
    printf("\nast_destroy(): tree memory freed.\n");
    return status;
}

int main(int argc, char **argv)
{
    if (argc == 3)
        return run_rule(argv[1], argv[2]) == 0 ? 0 : 1;

    printf("==============================================================\n");
    printf(" MOISTURE RULE COMPILER (Binary Tree AST)\n");
    printf(" Jarwin Worquie Monboe | ID 26233 | Group A\n");
    printf("==============================================================\n");
    run_rule(RULE, VALUES);

    printf("\n");
    line();
    printf("[e] Error handling tests\n");
    line();
    const char *bad[][2] = {
        {"(moisture < 35", VALUES},                        /* missing ')' */
        {"rain_level > 5", VALUES},                        /* unknown name */
        {"moisture < 35 )", VALUES},                       /* extra ')' */
        {"moisture < && dry_soil == 1", VALUES},           /* missing operand */
        {"moisture # 35", VALUES},                         /* bad character */
        {"", VALUES},                                      /* empty rule */
        {"moisture < 35 && soil_wet == 0", "moisture=32"}, /* unbound name */
    };
    int n = (int)(sizeof bad / sizeof bad[0]);
    for (int i = 0; i < n; i++)
    {
        char err[256];
        Env env;
        printf("Test %d: \"%s\"  with  \"%s\"\n", i + 1, bad[i][0], bad[i][1]);
        Node *root = ast_parse(bad[i][0], err, sizeof err);
        if (!root)
        {
            printf("   -> %s\n\n", err);
            continue;
        }
        int r;
        if (env_parse(bad[i][1], &env, err, sizeof err) != 0 ||
            ast_evaluate(root, &env, &r, err, sizeof err) != 0)
            printf("   -> parsed OK, but evaluation stopped: %s\n\n", err);
        else
            printf("   -> result %d\n\n", r);
        ast_destroy(root);
    }
    return 0;
}
