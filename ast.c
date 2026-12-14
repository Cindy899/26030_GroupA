/*
 * ast.c  -  Moisture Rule Compiler (Binary Expression Tree / AST)
 * Student : Jarwin Worquie Monboe   ID: 26233   Group: A
 *
 * Pipeline:  rule text -> lexer (tokens) -> recursive-descent parser -> AST
 *            AST -> traversals / evaluation / node count / height
 *            AST -> three-address code (TAC) and stack-VM code -> VM run
 */
#include "ast.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* =====================================================================
   StrBuf helpers
   ===================================================================== */
void sb_init(StrBuf *sb)
{
    sb->cap = 256;
    sb->len = 0;
    sb->data = malloc(sb->cap);
    if (sb->data)
        sb->data[0] = '\0';
}

void sb_printf(StrBuf *sb, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int need = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);
    if (need < 0 || !sb->data)
        return;

    if (sb->len + (size_t)need + 1 > sb->cap)
    {
        size_t newcap = (sb->len + (size_t)need + 1) * 2;
        char *p = realloc(sb->data, newcap);
        if (!p)
            return;
        sb->data = p;
        sb->cap = newcap;
    }
    va_start(ap, fmt);
    vsnprintf(sb->data + sb->len, sb->cap - sb->len, fmt, ap);
    va_end(ap);
    sb->len += (size_t)need;
}

void sb_free(StrBuf *sb)
{
    free(sb->data);
    sb->data = NULL;
    sb->len = sb->cap = 0;
}

/* =====================================================================
   Known condition names (anything else is "unrecognized")
   ===================================================================== */
static const char *KNOWN_NAMES[] = {"moisture", "dry_soil", "soil_wet"};
#define KNOWN_COUNT (int)(sizeof(KNOWN_NAMES) / sizeof(KNOWN_NAMES[0]))

static int is_known_name(const char *s)
{
    for (int i = 0; i < KNOWN_COUNT; i++)
        if (strcmp(s, KNOWN_NAMES[i]) == 0)
            return 1;
    return 0;
}

/* =====================================================================
   Lexer
   ===================================================================== */
typedef enum
{
    T_NUM,
    T_NAME,
    T_OP,
    T_LPAREN,
    T_RPAREN,
    T_END
} TokType;

typedef struct
{
    TokType type;
    char text[32];
    int value;
    int pos; /* column in the input, for error messages */
} Tok;

#define MAX_TOKENS 256

static int tokenize(const char *s, Tok *toks, int *ntok, char *err, size_t errsz)
{
    int n = 0, i = 0;
    while (s[i])
    {
        if (isspace((unsigned char)s[i]))
        {
            i++;
            continue;
        }
        if (n >= MAX_TOKENS - 1)
        {
            snprintf(err, errsz, "Rule is too long (more than %d tokens).", MAX_TOKENS - 1);
            return -1;
        }
        Tok *t = &toks[n];
        t->pos = i + 1;
        t->value = 0;

        if (isdigit((unsigned char)s[i]))
        { /* number */
            int j = 0;
            long v = 0;
            while (isdigit((unsigned char)s[i]))
            {
                v = v * 10 + (s[i] - '0');
                if (v > 1000000)
                {
                    snprintf(err, errsz, "Number too large at position %d.", t->pos);
                    return -1;
                }
                if (j < 31)
                    t->text[j++] = s[i];
                i++;
            }
            t->text[j] = '\0';
            t->type = T_NUM;
            t->value = (int)v;
        }
        else if (isalpha((unsigned char)s[i]) || s[i] == '_')
        { /* name */
            int j = 0;
            while (isalnum((unsigned char)s[i]) || s[i] == '_')
            {
                if (j < 31)
                    t->text[j++] = s[i];
                i++;
            }
            t->text[j] = '\0';
            t->type = T_NAME;
        }
        else if (s[i] == '(')
        {
            strcpy(t->text, "(");
            t->type = T_LPAREN;
            i++;
        }
        else if (s[i] == ')')
        {
            strcpy(t->text, ")");
            t->type = T_RPAREN;
            i++;
        }
        else if (s[i] == '&' && s[i + 1] == '&')
        {
            strcpy(t->text, "&&");
            t->type = T_OP;
            i += 2;
        }
        else if (s[i] == '|' && s[i + 1] == '|')
        {
            strcpy(t->text, "||");
            t->type = T_OP;
            i += 2;
        }
        else if (s[i] == '=' && s[i + 1] == '=')
        {
            strcpy(t->text, "==");
            t->type = T_OP;
            i += 2;
        }
        else if (s[i] == '!' && s[i + 1] == '=')
        {
            strcpy(t->text, "!=");
            t->type = T_OP;
            i += 2;
        }
        else if (s[i] == '<' && s[i + 1] == '=')
        {
            strcpy(t->text, "<=");
            t->type = T_OP;
            i += 2;
        }
        else if (s[i] == '>' && s[i + 1] == '=')
        {
            strcpy(t->text, ">=");
            t->type = T_OP;
            i += 2;
        }
        else if (s[i] == '<')
        {
            strcpy(t->text, "<");
            t->type = T_OP;
            i++;
        }
        else if (s[i] == '>')
        {
            strcpy(t->text, ">");
            t->type = T_OP;
            i++;
        }
        else if (s[i] == '!')
        {
            strcpy(t->text, "!");
            t->type = T_OP;
            i++;
        }
        else
        {
            snprintf(err, errsz, "Syntax error: unexpected character '%c' at position %d.", s[i], i + 1);
            return -1;
        }
        n++;
    }
    toks[n].type = T_END;
    strcpy(toks[n].text, "end of rule");
    toks[n].pos = i + 1;
    *ntok = n;
    return 0;
}

/* =====================================================================
   Recursive-descent parser
   One function per precedence level (lowest first):
       parse_or   :  and  ( '||' and )*
       parse_and  :  cmp  ( '&&' cmp )*
       parse_cmp  :  unary [ ('<' | '>' | '<=' | '>=' | '==' | '!=') unary ]
       parse_unary:  '!' unary  |  primary
       parse_primary : NUMBER | NAME | '(' parse_or ')'
   ===================================================================== */
typedef struct
{
    Tok *toks;
    int pos;
    char *err;
    size_t errsz;
    int failed;
} Parser;

static Node *new_node(NodeType type, const char *text, int value, Node *l, Node *r)
{
    Node *n = malloc(sizeof(Node));
    if (!n)
        return NULL;
    n->type = type;
    strncpy(n->text, text, sizeof(n->text) - 1);
    n->text[sizeof(n->text) - 1] = '\0';
    n->value = value;
    n->left = l;
    n->right = r;
    return n;
}

static void fail(Parser *p, const char *fmt, ...)
{
    if (p->failed)
        return; /* keep only the first error */
    p->failed = 1;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(p->err, p->errsz, fmt, ap);
    va_end(ap);
}

static Tok *peek(Parser *p) { return &p->toks[p->pos]; }

static int peek_op(Parser *p, const char *op)
{
    return peek(p)->type == T_OP && strcmp(peek(p)->text, op) == 0;
}

static Node *parse_or(Parser *p);

static Node *parse_primary(Parser *p)
{
    Tok *t = peek(p);
    if (t->type == T_NUM)
    {
        p->pos++;
        return new_node(NODE_VAL, t->text, t->value, NULL, NULL);
    }
    if (t->type == T_NAME)
    {
        if (!is_known_name(t->text))
        {
            fail(p, "Unrecognized condition name '%s' at position %d "
                    "(known names: moisture, dry_soil, soil_wet).",
                 t->text, t->pos);
            return NULL;
        }
        p->pos++;
        return new_node(NODE_COND, t->text, 0, NULL, NULL);
    }
    if (t->type == T_LPAREN)
    {
        int open_pos = t->pos;
        p->pos++;
        Node *inside = parse_or(p);
        if (!inside)
            return NULL;
        if (peek(p)->type != T_RPAREN)
        {
            fail(p, "Syntax error: missing ')' for the '(' at position %d.", open_pos);
            ast_destroy(inside);
            return NULL;
        }
        p->pos++;
        return inside;
    }
    fail(p, "Syntax error: expected a number, condition name or '(' "
            "but found '%s' at position %d.",
         t->text, t->pos);
    return NULL;
}

static Node *parse_unary(Parser *p)
{
    if (peek_op(p, "!"))
    {
        p->pos++;
        Node *child = parse_unary(p);
        if (!child)
            return NULL;
        return new_node(NODE_OP, "!", 0, child, NULL);
    }
    return parse_primary(p);
}

static Node *parse_cmp(Parser *p)
{
    Node *left = parse_unary(p);
    if (!left)
        return NULL;

    static const char *cmp_ops[] = {"<", ">", "<=", ">=", "==", "!="};
    for (int i = 0; i < 6; i++)
    {
        if (peek_op(p, cmp_ops[i]))
        {
            p->pos++;
            Node *right = parse_unary(p);
            if (!right)
            {
                ast_destroy(left);
                return NULL;
            }
            return new_node(NODE_OP, cmp_ops[i], 0, left, right);
        }
    }
    return left;
}

static Node *parse_and(Parser *p)
{
    Node *left = parse_cmp(p);
    if (!left)
        return NULL;
    while (peek_op(p, "&&"))
    {
        p->pos++;
        Node *right = parse_cmp(p);
        if (!right)
        {
            ast_destroy(left);
            return NULL;
        }
        left = new_node(NODE_OP, "&&", 0, left, right);
    }
    return left;
}

static Node *parse_or(Parser *p)
{
    Node *left = parse_and(p);
    if (!left)
        return NULL;
    while (peek_op(p, "||"))
    {
        p->pos++;
        Node *right = parse_and(p);
        if (!right)
        {
            ast_destroy(left);
            return NULL;
        }
        left = new_node(NODE_OP, "||", 0, left, right);
    }
    return left;
}

Node *ast_parse(const char *rule, char *err, size_t errsz)
{
    Tok toks[MAX_TOKENS];
    int ntok = 0;
    err[0] = '\0';

    if (!rule || tokenize(rule, toks, &ntok, err, errsz) != 0)
        return NULL;
    if (ntok == 0)
    {
        snprintf(err, errsz, "Syntax error: the rule is empty.");
        return NULL;
    }

    Parser p = {toks, 0, err, errsz, 0};
    Node *root = parse_or(&p);
    if (!root)
        return NULL;

    if (peek(&p)->type != T_END)
    { /* extra tokens like "moisture < 35 )" */
        Tok *t = peek(&p);
        if (t->type == T_RPAREN)
            snprintf(err, errsz, "Syntax error: extra ')' at position %d.", t->pos);
        else
            snprintf(err, errsz, "Syntax error: unexpected '%s' at position %d.", t->text, t->pos);
        ast_destroy(root);
        return NULL;
    }
    return root;
}

/* =====================================================================
   Memory cleanup - post-order: free children first, then the parent
   ===================================================================== */
void ast_destroy(Node *root)
{
    if (!root)
        return;
    ast_destroy(root->left);
    ast_destroy(root->right);
    free(root);
}

/* =====================================================================
   Traversals
   ===================================================================== */
static void put_label(const Node *n, StrBuf *sb)
{
    if (n->type == NODE_VAL)
        sb_printf(sb, "%d ", n->value);
    else
        sb_printf(sb, "%s ", n->text);
}

void ast_preorder(const Node *n, StrBuf *sb) /* Root, Left, Right */
{
    if (!n)
        return;
    put_label(n, sb);
    ast_preorder(n->left, sb);
    ast_preorder(n->right, sb);
}

void ast_postorder(const Node *n, StrBuf *sb) /* Left, Right, Root */
{
    if (!n)
        return;
    ast_postorder(n->left, sb);
    ast_postorder(n->right, sb);
    put_label(n, sb);
}

void ast_inorder(const Node *n, StrBuf *sb) /* Left, Root, Right */
{
    if (!n)
        return;
    if (n->type != NODE_OP)
    {
        put_label(n, sb);
        return;
    }

    if (strcmp(n->text, "!") == 0)
    { /* unary: ! child */
        sb_printf(sb, "! ");
        ast_inorder(n->left, sb);
        return;
    }
    sb_printf(sb, "( "); /* brackets keep the meaning */
    ast_inorder(n->left, sb);
    sb_printf(sb, "%s ", n->text);
    ast_inorder(n->right, sb);
    sb_printf(sb, ") ");
}

/* ---------- sideways tree drawing ---------- */
static void node_name(const Node *n, char *out, size_t sz)
{
    if (n->type == NODE_OP)
        snprintf(out, sz, "OP(%s)", n->text);
    else if (n->type == NODE_COND)
        snprintf(out, sz, "COND(%s)", n->text);
    else
        snprintf(out, sz, "VAL(%d)", n->value);
}

static void draw(const Node *n, const char *prefix, int is_last, StrBuf *sb)
{
    char name[48];
    node_name(n, name, sizeof name);
    sb_printf(sb, "%s%s%s\n", prefix, is_last ? "\\-- " : "|-- ", name);

    char next[256];
    snprintf(next, sizeof next, "%s%s", prefix, is_last ? "    " : "|   ");
    if (n->left && n->right)
    {
        draw(n->left, next, 0, sb);
        draw(n->right, next, 1, sb);
    }
    else if (n->left)
    {
        draw(n->left, next, 1, sb);
    }
    else if (n->right)
    {
        draw(n->right, next, 1, sb);
    }
}

void ast_print_tree(const Node *root, StrBuf *sb)
{
    if (!root)
    {
        sb_printf(sb, "(empty tree)\n");
        return;
    }
    char name[48];
    node_name(root, name, sizeof name);
    sb_printf(sb, "%s\n", name);
    if (root->left && root->right)
    {
        draw(root->left, "", 0, sb);
        draw(root->right, "", 1, sb);
    }
    else if (root->left)
    {
        draw(root->left, "", 1, sb);
    }
}

/* =====================================================================
   Statistics
   ===================================================================== */
int ast_count_nodes(const Node *n)
{
    if (!n)
        return 0;
    return 1 + ast_count_nodes(n->left) + ast_count_nodes(n->right);
}

int ast_height(const Node *n)
{
    if (!n)
        return 0;
    int hl = ast_height(n->left);
    int hr = ast_height(n->right);
    return 1 + (hl > hr ? hl : hr);
}

/* =====================================================================
   Bindings  "moisture=32, dry_soil=0, soil_wet=0"
   ===================================================================== */
int env_parse(const char *text, Env *env, char *err, size_t errsz)
{
    env->count = 0;
    err[0] = '\0';
    const char *s = text ? text : "";

    while (*s)
    {
        while (*s == ' ' || *s == ',' || *s == ';' || *s == '\t')
            s++;
        if (!*s)
            break;

        char name[32];
        int j = 0;
        while (isalnum((unsigned char)*s) || *s == '_')
        {
            if (j < 31)
                name[j++] = *s;
            s++;
        }
        name[j] = '\0';
        while (*s == ' ')
            s++;
        if (j == 0 || *s != '=')
        {
            snprintf(err, errsz, "Values must look like  name=number, name=number");
            return -1;
        }
        s++;
        while (*s == ' ')
            s++;
        char *end;
        long v = strtol(s, &end, 10);
        if (end == s)
        {
            snprintf(err, errsz, "Missing number after '%s='.", name);
            return -1;
        }
        s = end;
        if (env->count >= MAX_BINDINGS)
        {
            snprintf(err, errsz, "Too many values (max %d).", MAX_BINDINGS);
            return -1;
        }
        strcpy(env->items[env->count].name, name);
        env->items[env->count].value = (int)v;
        env->count++;
    }
    return 0;
}

static int env_lookup(const Env *env, const char *name, int *out)
{
    for (int i = 0; env && i < env->count; i++)
        if (strcmp(env->items[i].name, name) == 0)
        {
            *out = env->items[i].value;
            return 1;
        }
    return 0;
}

/* =====================================================================
   Evaluation (post-order: work out children, then apply the operator)
   ===================================================================== */
static int apply_op(const char *op, int a, int b)
{
    if (strcmp(op, "&&") == 0)
        return (a != 0) && (b != 0);
    if (strcmp(op, "||") == 0)
        return (a != 0) || (b != 0);
    if (strcmp(op, "<") == 0)
        return a < b;
    if (strcmp(op, ">") == 0)
        return a > b;
    if (strcmp(op, "<=") == 0)
        return a <= b;
    if (strcmp(op, ">=") == 0)
        return a >= b;
    if (strcmp(op, "==") == 0)
        return a == b;
    if (strcmp(op, "!=") == 0)
        return a != b;
    return 0;
}

int ast_evaluate(const Node *n, const Env *env, int *result, char *err, size_t errsz)
{
    if (!n)
    {
        snprintf(err, errsz, "Nothing to evaluate (empty tree).");
        return -1;
    }

    if (n->type == NODE_VAL)
    {
        *result = n->value;
        return 0;
    }

    if (n->type == NODE_COND)
    {
        if (!env_lookup(env, n->text, result))
        {
            snprintf(err, errsz, "Unbound name: no value was given for '%s'.", n->text);
            return -1;
        }
        return 0;
    }

    if (strcmp(n->text, "!") == 0)
    {
        int a;
        if (ast_evaluate(n->left, env, &a, err, errsz) != 0)
            return -1;
        *result = (a == 0);
        return 0;
    }

    int a, b;
    if (ast_evaluate(n->left, env, &a, err, errsz) != 0)
        return -1;
    if (ast_evaluate(n->right, env, &b, err, errsz) != 0)
        return -1;
    *result = apply_op(n->text, a, b);
    return 0;
}

/* =====================================================================
   Code generation 1: Three-Address Code (TAC)
   Leaves are written straight in; every operator gets a new temp tN.
   ===================================================================== */
static void leaf_text(const Node *n, const Env *env, char *out, size_t sz)
{
    int v;
    if (n->type == NODE_VAL)
        snprintf(out, sz, "%d", n->value);
    else if (env_lookup(env, n->text, &v))
        snprintf(out, sz, "%s(%d)", n->text, v);
    else
        snprintf(out, sz, "%s", n->text);
}

static void tac_rec(const Node *n, const Env *env, StrBuf *sb, int *temp, char *out, size_t sz)
{
    if (n->type != NODE_OP)
    {
        leaf_text(n, env, out, sz);
        return;
    }

    char a[48], b[48];
    if (strcmp(n->text, "!") == 0)
    {
        tac_rec(n->left, env, sb, temp, a, sizeof a);
        int t = ++(*temp);
        sb_printf(sb, "t%d = ! %s\n", t, a);
        snprintf(out, sz, "t%d", t);
        return;
    }
    tac_rec(n->left, env, sb, temp, a, sizeof a);
    tac_rec(n->right, env, sb, temp, b, sizeof b);
    int t = ++(*temp);
    sb_printf(sb, "t%d = %s %s %s\n", t, a, n->text, b);
    snprintf(out, sz, "t%d", t);
}

void ast_gen_tac(const Node *root, const Env *env, StrBuf *sb)
{
    if (!root)
        return;
    int temp = 0;
    char last[48];
    tac_rec(root, env, sb, &temp, last, sizeof last);
    sb_printf(sb, "RESULT %s\n", last);
}

/* =====================================================================
   Code generation 2: stack-VM instructions (post-order walk)
   ===================================================================== */
typedef enum
{
    I_LOAD_COND,
    I_PUSH_VAL,
    I_CMP_LT,
    I_CMP_GT,
    I_CMP_LE,
    I_CMP_GE,
    I_CMP_EQ,
    I_CMP_NE,
    I_AND,
    I_OR,
    I_NOT,
    I_HALT
} OpCode;

typedef struct
{
    OpCode op;
    char name[32];
    int value;
} Instr;

#define MAX_CODE 512
typedef struct
{
    Instr code[MAX_CODE];
    int n;
} Program;

static const char *opcode_name(OpCode op)
{
    switch (op)
    {
    case I_LOAD_COND:
        return "LOAD_COND";
    case I_PUSH_VAL:
        return "PUSH_VAL";
    case I_CMP_LT:
        return "CMP_LT";
    case I_CMP_GT:
        return "CMP_GT";
    case I_CMP_LE:
        return "CMP_LE";
    case I_CMP_GE:
        return "CMP_GE";
    case I_CMP_EQ:
        return "CMP_EQ";
    case I_CMP_NE:
        return "CMP_NE";
    case I_AND:
        return "AND_COND";
    case I_OR:
        return "OR_COND";
    case I_NOT:
        return "NOT_COND";
    default:
        return "HALT";
    }
}

static void emit(Program *p, OpCode op, const char *name, int value)
{
    if (p->n >= MAX_CODE)
        return;
    p->code[p->n].op = op;
    snprintf(p->code[p->n].name, sizeof p->code[p->n].name, "%s", name ? name : "");
    p->code[p->n].value = value;
    p->n++;
}

static void gen_rec(const Node *n, Program *p)
{
    if (!n)
        return;
    if (n->type == NODE_VAL)
    {
        emit(p, I_PUSH_VAL, NULL, n->value);
        return;
    }
    if (n->type == NODE_COND)
    {
        emit(p, I_LOAD_COND, n->text, 0);
        return;
    }

    gen_rec(n->left, p);
    gen_rec(n->right, p);

    const char *o = n->text;
    if (!strcmp(o, "<"))
        emit(p, I_CMP_LT, NULL, 0);
    else if (!strcmp(o, ">"))
        emit(p, I_CMP_GT, NULL, 0);
    else if (!strcmp(o, "<="))
        emit(p, I_CMP_LE, NULL, 0);
    else if (!strcmp(o, ">="))
        emit(p, I_CMP_GE, NULL, 0);
    else if (!strcmp(o, "=="))
        emit(p, I_CMP_EQ, NULL, 0);
    else if (!strcmp(o, "!="))
        emit(p, I_CMP_NE, NULL, 0);
    else if (!strcmp(o, "&&"))
        emit(p, I_AND, NULL, 0);
    else if (!strcmp(o, "||"))
        emit(p, I_OR, NULL, 0);
    else if (!strcmp(o, "!"))
        emit(p, I_NOT, NULL, 0);
}

static void build_program(const Node *root, Program *p)
{
    p->n = 0;
    gen_rec(root, p);
    emit(p, I_HALT, NULL, 0);
}

void ast_gen_vm(const Node *root, const Env *env, StrBuf *sb)
{
    if (!root)
        return;
    static Program prog; /* static: keeps a big array off the stack */
    build_program(root, &prog);
    for (int i = 0; i < prog.n; i++)
    {
        Instr *in = &prog.code[i];
        int v;
        if (in->op == I_LOAD_COND)
        {
            if (env_lookup(env, in->name, &v))
                sb_printf(sb, "LOAD_COND %s [%d]\n", in->name, v);
            else
                sb_printf(sb, "LOAD_COND %s\n", in->name);
        }
        else if (in->op == I_PUSH_VAL)
        {
            sb_printf(sb, "PUSH_VAL %d\n", in->value);
        }
        else
        {
            sb_printf(sb, "%s\n", opcode_name(in->op));
        }
    }
}

int ast_run_vm(const Node *root, const Env *env, int *result, char *err, size_t errsz)
{
    static Program prog;
    int stack[MAX_CODE];
    int top = -1;

    if (!root)
    {
        snprintf(err, errsz, "Nothing to run.");
        return -1;
    }
    build_program(root, &prog);

    for (int pc = 0; pc < prog.n; pc++)
    {
        Instr *in = &prog.code[pc];
        int a, b, v;
        switch (in->op)
        {
        case I_LOAD_COND:
            if (!env_lookup(env, in->name, &v))
            {
                snprintf(err, errsz, "Unbound name: no value was given for '%s'.", in->name);
                return -1;
            }
            stack[++top] = v;
            break;
        case I_PUSH_VAL:
            stack[++top] = in->value;
            break;
        case I_NOT:
            if (top < 0)
            {
                snprintf(err, errsz, "VM stack underflow.");
                return -1;
            }
            stack[top] = (stack[top] == 0);
            break;
        case I_HALT:
            if (top != 0)
            {
                snprintf(err, errsz, "VM finished with a bad stack.");
                return -1;
            }
            *result = stack[top];
            return 0;
        default: /* all binary instructions */
            if (top < 1)
            {
                snprintf(err, errsz, "VM stack underflow.");
                return -1;
            }
            b = stack[top--];
            a = stack[top];
            switch (in->op)
            {
            case I_CMP_LT:
                stack[top] = a < b;
                break;
            case I_CMP_GT:
                stack[top] = a > b;
                break;
            case I_CMP_LE:
                stack[top] = a <= b;
                break;
            case I_CMP_GE:
                stack[top] = a >= b;
                break;
            case I_CMP_EQ:
                stack[top] = a == b;
                break;
            case I_CMP_NE:
                stack[top] = a != b;
                break;
            case I_AND:
                stack[top] = (a != 0) && (b != 0);
                break;
            case I_OR:
                stack[top] = (a != 0) || (b != 0);
                break;
            default:
                break;
            }
        }
    }
    snprintf(err, errsz, "VM program has no HALT.");
    return -1;
}
