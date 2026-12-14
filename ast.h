/*
 * ast.h  -  Moisture Rule Compiler (Binary Expression Tree / AST)
 * Student : Jarwin Worquie Monboe   ID: 26233   Group: A
 *
 * This header holds everything the UI programs (CLI and GTK) need:
 * the AST node type, the parser, traversals, evaluation, statistics,
 * code generation (TAC + stack VM) and memory cleanup.
 */
#ifndef AST_H
#define AST_H

#include <stddef.h>

/* ---------- small growable text buffer (used for all output) ---------- */
typedef struct
{
    char *data;
    size_t len;
    size_t cap;
} StrBuf;

void sb_init(StrBuf *sb);
void sb_printf(StrBuf *sb, const char *fmt, ...);
void sb_free(StrBuf *sb);

/* ---------- AST node ---------- */
typedef enum
{
    NODE_OP,   /* operator: &&  ||  !  <  >  <=  >=  ==  != */
    NODE_COND, /* condition name: moisture, dry_soil, soil_wet */
    NODE_VAL   /* number constant: 35, 1, 0 ... */
} NodeType;

typedef struct Node
{
    NodeType type;
    char text[32];     /* operator symbol or condition name */
    int value;         /* used when type == NODE_VAL */
    struct Node *left; /* for '!' the only child is kept here */
    struct Node *right;
} Node;

/* ---------- variable bindings (e.g. "moisture=32, dry_soil=0") ---------- */
#define MAX_BINDINGS 16
typedef struct
{
    char name[32];
    int value;
} Binding;

typedef struct
{
    Binding items[MAX_BINDINGS];
    int count;
} Env;

/* ---------- API ---------- */

/* Parse a rule string into an AST. Returns NULL on error and writes a
   readable message into err (size errsz). */
Node *ast_parse(const char *rule, char *err, size_t errsz);

/* Free every node of the tree (post-order). Safe to call with NULL. */
void ast_destroy(Node *root);

/* Traversals - write the tokens into sb, separated by spaces. */
void ast_preorder(const Node *n, StrBuf *sb);
void ast_inorder(const Node *n, StrBuf *sb); /* fully bracketed */
void ast_postorder(const Node *n, StrBuf *sb);

/* Draw the tree sideways with |-- and \-- branches. */
void ast_print_tree(const Node *root, StrBuf *sb);

/* Statistics */
int ast_count_nodes(const Node *n);
int ast_height(const Node *n); /* levels: a single node has height 1 */

/* Parse "name=value, name=value" into env. Returns 0 on success. */
int env_parse(const char *text, Env *env, char *err, size_t errsz);

/* Evaluate the tree. Returns 0 on success and stores 0/1 (or a number)
   in *result. Returns -1 and fills err if a name has no value. */
int ast_evaluate(const Node *n, const Env *env, int *result,
                 char *err, size_t errsz);

/* Code generation: three-address code (TAC) and stack-VM instructions. */
void ast_gen_tac(const Node *root, const Env *env, StrBuf *sb);
void ast_gen_vm(const Node *root, const Env *env, StrBuf *sb);

/* Run the generated stack-VM program and return its result (checks that
   the generated code gives the same answer as tree evaluation). */
int ast_run_vm(const Node *root, const Env *env, int *result,
               char *err, size_t errsz);

#endif
