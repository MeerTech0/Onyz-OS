/* Bash loadable builtin: shows the rest of a predicted command in grey after
   the cursor. The text is painted just before readline waits for a key and
   wiped when the key arrives. rl_redisplay_function has to stay as it is:
   readline treats the terminal as a dumb one when it is replaced. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <poll.h>

typedef int cmd_fn(int, int);
typedef struct { char *line, *timestamp; void *data; } HIST_ENTRY;
typedef struct word_desc { char *word; int flags; } WORD_DESC;
typedef struct word_list { struct word_list *next; WORD_DESC *word; } WORD_LIST;
struct builtin { char *name; int (*fn)(WORD_LIST *); int flags;
                 char *const *long_doc; const char *short_doc; char *handle; };

extern int (*rl_getc_function)(FILE *);
extern void (*rl_deprep_term_function)(void);
extern cmd_fn *rl_last_func, rl_complete, rl_forward_char, rl_end_of_line;
extern void *rl_attempted_completion_function;
extern char *rl_line_buffer;
extern int rl_point, rl_end, rl_visible_prompt_length, history_length, _rl_last_c_pos;
extern unsigned long rl_readline_state;
extern FILE *rl_outstream;
extern HIST_ENTRY **history_list(void);
extern int rl_insert_text(const char *);
extern int rl_add_defun(const char *, cmd_fn *, int);
extern int rl_bind_keyseq(const char *, cmd_fn *);
extern cmd_fn *rl_function_of_keyseq(const char *, void *, int *);
extern void rl_get_screen_size(int *, int *);

/* Searches, a numeric argument, a macro and completion. */
#define BUSY (0x80 | 0x100 | 0x200 | 0x400 | 0x800 | 0x4000)
#define MIDKEY 0x40

static int (*old_getc)(FILE *);
static void (*old_deprep)(void);
static cmd_fn *old_tab;
static char **common, colour[32] = "90";
static int shown, bound, ncommon;

static int usable(const char *s) {
    for (; *s; s++) if ((unsigned char)*s < 32 || *s == 127) return 0;
    return 1;
}

static const char *rest_of(const char *cand) {
    return !strncmp(cand, rl_line_buffer, rl_end) && cand[rl_end] && usable(cand)
        ? cand + rl_end : NULL;
}

static const char *find(void) {
    /* read -e clears the completion function; answers to a script's question
       must not bring up old commands. */
    if (!rl_attempted_completion_function || (rl_readline_state & BUSY)
        || !rl_end || rl_point != rl_end) return NULL;
    HIST_ENTRY **h = history_list();
    const char *r;
    for (int i = h ? history_length - 1 : -1; i >= 0; i--)
        if (h[i] && (r = rest_of(h[i]->line))) return r;
    for (int i = 0; i < ncommon; i++)
        if ((r = rest_of(common[i]))) return r;
    return NULL;
}

static void draw(const char *s) {
    int rows, cols, width = 0;
    const char *p = s;
    mbstate_t st = {0};
    rl_get_screen_size(&rows, &cols);
    /* Stops one short of the edge, so the terminal never wraps the line. */
    int column = _rl_last_c_pos;
    /* Outside UTF-8 that counts the prompt's colour codes as well. */
    if (MB_CUR_MAX == 1 && cols > 0) column = (rl_visible_prompt_length + rl_end) % cols;
    int room = cols - column - 1;
    while (*p) {
        wchar_t w;
        size_t n = mbrtowc(&w, p, MB_CUR_MAX, &st);
        if (n == 0 || n > 16) break;
        int c = wcwidth(w);
        if (c < 0 || width + c > room) break;
        width += c; p += n;
    }
    if (!width) return;
    fprintf(rl_outstream, "\033[%sm%.*s\033[39m\033[%dD", colour, (int)(p - s), s, width);
    fflush(rl_outstream);
    shown = 1;
}

static void wipe(void) {
    if (shown) { fputs("\033[K", rl_outstream); shown = 0; }
}

/* Ctrl+C never comes back through getc_hook, but it does come here. */
static void deprep(void) {
    wipe();
    fflush(rl_outstream);
    if (old_deprep) old_deprep();
}

static int accept(void) {
    const char *s = find();
    if (!s) return 0;
    rl_insert_text(s);
    return 1;
}

static int tab(int n, int k) {
    if (accept()) return 0;
    /* Completion lists the choices when the last key was completion too. */
    if (rl_last_func == tab) rl_last_func = old_tab;
    return old_tab(n, k);
}
static int right(int n, int k) { return accept() ? 0 : rl_forward_char(n, k); }
static int end(int n, int k) { return accept() ? 0 : rl_end_of_line(n, k); }

static void bind_all(const char *const *keys, cmd_fn *from, cmd_fn *to) {
    for (; *keys; keys++)
        if (rl_function_of_keyseq(*keys, NULL, NULL) == from) rl_bind_keyseq(*keys, to);
}

static int getc_hook(FILE *f) {
    /* The first key is read after inputrc, so a user's own keys are known. */
    if (!bound) {
        bound = 1;
        old_tab = rl_function_of_keyseq("\t", NULL, NULL);
        if (old_tab) rl_bind_keyseq("\\t", tab); else old_tab = rl_complete;
        bind_all((const char *const[]){"\033[C", "\033OC", NULL}, rl_forward_char, right);
        bind_all((const char *const[]){"\033[F", "\033OF", "\005", NULL}, rl_end_of_line, end);
    }
    /* With more keys waiting, the line on screen may be behind the buffer. */
    struct pollfd p = {fileno(f), POLLIN, 0};
    const char *s = rl_readline_state & MIDKEY ? NULL : find();
    if (s && poll(&p, 1, 0) == 0) draw(s);
    int c = old_getc(f);
    wipe();
    return c;
}

static int run(WORD_LIST *l) {
    if (!l) { fputs("usage: predict FILE [COLOUR]\n", stderr); return 2; }
    if (l->next) {
        const char *c = l->next->word->word;
        if (strlen(c) < sizeof colour && !c[strspn(c, "0123456789;")]) strcpy(colour, c);
    }
    FILE *f = fopen(l->word->word, "r");
    if (!f) { perror(l->word->word); return 1; }
    char *line = NULL; size_t cap = 0; ssize_t n;
    while ((n = getline(&line, &cap, f)) > 0) {
        if (line[n - 1] == '\n') line[--n] = 0;
        if (!n || *line == '#') continue;
        char **m = realloc(common, (ncommon + 1) * sizeof *m);
        if (!m) break;
        common = m;
        common[ncommon++] = strdup(line);
    }
    free(line); fclose(f);
    return 0;
}

int predict_builtin_load(char *name) {
    (void)name;
    old_getc = rl_getc_function; rl_getc_function = getc_hook;
    old_deprep = rl_deprep_term_function; rl_deprep_term_function = deprep;
    rl_add_defun("predict-or-complete", tab, -1);
    return 1;
}

static char *doc[] = {"Load common commands to predict from FILE. COLOUR is the number of a",
                    "terminal colour, such as 90 or 38;2;128;128;128.", NULL};
struct builtin predict_struct = {"predict", run, 1, doc, "predict FILE [COLOUR]", 0};
