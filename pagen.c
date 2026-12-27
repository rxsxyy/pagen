#define _POSIX_C_SOURCE 200809L

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <getopt.h>
#include <limits.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define VERSION "3-re"

enum
{
    RAW = 1 << 0,
    EXACT = 1 << 1
};

enum
{
    OPT_HELP = 256,
    OPT_VERSION
};

static const struct option options[] =
{
    {"output", required_argument, NULL, 'o'},
    {"recursive", no_argument, NULL, 'r'},
    {"metadata", required_argument, NULL, 'm'},
    {"verbose", no_argument, NULL, 'v'},
    {"help", no_argument, NULL, OPT_HELP},
    {"version", no_argument, NULL, OPT_VERSION},
    {NULL, 0, NULL, 0},
};

struct element
{
    const char *md_block;
    const char *md_inline;
    const char *html_tag_open;
    const char *html_tag_close;
    int raw;
};

static const struct element block_elements[] =
{
    {"---", NULL, "<hr>", NULL, EXACT},
    {"###### ", NULL, "<h6>", "</h6>", 0},
    {"##### ", NULL, "<h5>", "</h5>", 0},
    {"#### ", NULL, "<h4>", "</h4>", 0},
    {"### ", NULL, "<h3>", "</h3>", 0},
    {"## ", NULL, "<h2>", "</h2>", 0},
    {"# ", NULL, "<h1>", "</h1>", 0},
    {"", NULL, "<p>", "</p>", 0},
};

static const struct element inline_elements[] =
{
    {NULL, "`", "<code>", "</code>", RAW},
    {NULL, "***", "<b><i>", "</i></b>", 0},
    {NULL, "___", "<b><i>", "</i></b>", 0},
    {NULL, "**", "<b>", "</b>", 0},
    {NULL, "__", "<b>", "</b>", 0},
    {NULL, "*", "<i>", "</i>", 0},
    {NULL, "_", "<i>", "</i>", 0},
    {NULL, "~~", "<del>", "</del>", 0},
    {NULL, NULL, NULL, NULL, 0},
};

static void html_putc(const char *s, const char *end, FILE *out)
{
    for (; s < end; s++)
        putc(*s, out);
}

// for code, where html has to show up as text
static void html_escape(const char *s, const char *end, FILE *out)
{
    for (; s < end; s++)
    {
        switch (*s)
        {
            case '<':
                fputs("&lt;", out);
                break;
            case '>':
                fputs("&gt;", out);
                break;
            case '&':
                fputs("&amp;", out);
                break;
            default:
                putc(*s, out);
        }
    }
}

static const char *find(const char *s, const char *end, const char *pat)
{
    size_t n = strlen(pat);

    for (; s + n <= end; s++)
        if (!memcmp(s, pat, n))
            return s;

    return NULL;
}

static int line_break(const char *s, const char *end)
{
    return (*s == '\\' && s + 1 == end) || (end - s == 2 && !strncmp(s, "  ", 2));
}

static const char *render_span(const char *s, const char *start, const char *end, FILE *out);

static const char *render_link(const char *s, const char *end, FILE *out);

static void inline_markdown(const char *s, const char *end, FILE *out)
{
    const char *start = s;
    const char *next;

    while (s < end)
    {
        if (line_break(s, end))
        {
            fputs("<br>", out);
            break;
        }

        if (*s == '\\')
        {
            html_putc(s + 1, s + 2, out);
            s += 2;
            continue;
        }

        if ((next = render_span(s, start, end, out)) || (next = render_link(s, end, out)))
        {
            s = next;
            continue;
        }

        html_putc(s, s + 1, out);
        s++;
    }
}

static const char *render_span(const char *s, const char *start, const char *end, FILE *out)
{
    const struct element *sp;
    const char *e;
    size_t n;

    for (sp = inline_elements; sp->md_inline; sp++)
    {
        n = strlen(sp->md_inline);

        if (strncmp(s, sp->md_inline, n) || s + n >= end)
            continue;

        if (!(sp->raw & RAW) && isspace((unsigned char)s[n]))
            continue;
        if (*s == '_' && s > start && isalnum((unsigned char)s[-1]))
            continue;

        e = find(s + n, end, sp->md_inline);
        if (!e || e == s + n)
            continue;

        fputs(sp->html_tag_open, out);
        if (sp->raw & RAW)
            html_escape(s + n, e, out);
        else
            inline_markdown(s + n, e, out);
        fputs(sp->html_tag_close, out);

        return e + n;
    }

    return NULL;
}

static const char *render_link(const char *s, const char *end, FILE *out)
{
    int img = !strncmp(s, "![", 2);
    const char *mid, *e, *url_end, *title;

    if (!img && *s != '[')
        return NULL;

    if (!(mid = find(s + 1 + img, end, "](")) || !(e = find(mid + 2, end, ")")))
        return NULL;

    url_end = e;
    title = find(mid + 2, e, " \"");
    if (title && e[-1] == '"')
        url_end = title;
    else
        title = NULL;

    fputs(img ? "<img src=\"" : "<a href=\"", out);
    html_putc(mid + 2, url_end, out);
    if (title)
    {
        fputs("\" title=\"", out);
        html_putc(title + 2, e - 1, out);
    }

    if (img)
    {
        fputs("\" alt=\"", out);
        html_putc(s + 2, mid, out);
        fputs("\">", out);
    }
    else
    {
        fputs("\">", out);
        inline_markdown(s + 1, mid, out);
        fputs("</a>", out);
    }

    return e + 1;
}

static size_t list_marker(const char *s)
{
    size_t n = strspn(s, "0123456789");

    if (!strncmp(s, "- ", 2))
        return 2;

    if (n && !strncmp(s + n, ". ", 2))
        return n + 2;

    return 0;
}

static int read_line(FILE *in, char **line, size_t *cap, char **end)
{
    if (getline(line, cap, in) == -1)
        return 0;

    *end = *line + strcspn(*line, "\r\n");
    **end = '\0';
    return 1;
}

static const struct element *match_block(const char *line)
{
    const struct element *b = block_elements;

    for (;; b++)
        if (b->raw & EXACT ? !strcmp(line, b->md_block) : !strncmp(line, b->md_block, strlen(b->md_block)))
            return b;
}

static void render_block(const struct element *b, const char *s, const char *end, FILE *out)
{
    fputs(b->html_tag_open, out);
    if (b->html_tag_close)
    {
        inline_markdown(s + strlen(b->md_block), end, out);
        fputs(b->html_tag_close, out);
    }
    putc('\n', out);
}

static void render_fence(FILE *in, char **line, size_t *cap, FILE *out)
{
    char *end;

    fputs("<pre><code>", out);
    while (read_line(in, line, cap, &end) && strncmp(*line, "```", 3))
    {
        html_escape(*line, end, out);
        putc('\n', out);
    }
    fputs("</code></pre>\n", out);
}

static const char *update_list(const char *list, const char *line, size_t m, FILE *out)
{
    const char *kind = *line == '-' ? "ul" : "ol";

    if (list && (!m || strcmp(list, kind)))
    {
        fprintf(out, "</%s>\n", list);
        list = NULL;
    }
    if (m && !list)
    {
        fprintf(out, "<%s>\n", kind);
        list = kind;
    }
    return list;
}

static int render(FILE *in, FILE *out)
{
    char *line = NULL, *end;
    size_t cap = 0, m;
    const char *list = NULL;

    while (read_line(in, &line, &cap, &end))
    {
        m = list_marker(line);
        list = update_list(list, line, m, out);

        if (!strncmp(line, "```", 3))
            render_fence(in, &line, &cap, out);
        else if (m)
        {
            fputs("<li>", out);
            inline_markdown(line + m, end, out);
            fputs("</li>\n", out);
        }
        else if (end != line)
            render_block(match_block(line), line, end, out);
    }
    free(line);

    update_list(list, "", 0, out);
    return ferror(in);
}

static int write_page(FILE *in, FILE *metadata, FILE *out)
{
    int c, ret = 0;

    fputs("<!DOCTYPE html>\n<html>\n<head>\n<meta charset=\"utf-8\">\n<meta name=\"viewport\" content=\"width=device-width, initial-scale=1.0\">\n", out);

    if (metadata)
    {
        rewind(metadata);
        while ((c = getc(metadata)) != EOF)
            putc(c, out);

        if (ferror(metadata))
        {
            fprintf(stderr, "[pagen]: error reading metadata file\n");
            ret = 1;
        }
    }

    fputs("</head>\n<body>\n", out);
    if (render(in, out))
    {
        fprintf(stderr, "[pagen]: error reading file\n");
        ret = 1;
    }
    fputs("</body>\n</html>\n", out);

    return ret;
}

static int make_parents(const char *path)
{
    char dir[PATH_MAX];
    char *p;

    if (snprintf(dir, sizeof(dir), "%s", path) >= (int)sizeof(dir))
    {
        errno = ENAMETOOLONG;
        return -1;
    }

    for (p = dir + 1; *dir && (p = strchr(p, '/')); p++)
    {
        *p = '\0';
        if (mkdir(dir, 0755) && errno != EEXIST)
            return -1;
        *p = '/';
    }

    return 0;
}

static int same_file(FILE *in, const char *path)
{
    struct stat a, b;

    return !fstat(fileno(in), &a) && !stat(path, &b) && a.st_dev == b.st_dev && a.st_ino == b.st_ino;
}

static FILE *open_output(FILE *in, const char *path)
{
    FILE *out;

    if (same_file(in, path))
    {
        fprintf(stderr, "[pagen]: input and output are the same file '%s'\n", path);
        return NULL;
    }

    if (make_parents(path) || !(out = fopen(path, "w")))
    {
        fprintf(stderr, "[pagen]: cannot create file '%s': %s\n", path, strerror(errno));
        return NULL;
    }

    return out;
}

static int convert_file(const char *in_path, const char *out_path, FILE *metadata, int verbose)
{
    FILE *in, *out;
    int ret;

    in = strcmp(in_path, "-") ? fopen(in_path, "r") : stdin;
    if (!in)
    {
        fprintf(stderr, "[pagen]: cannot open file '%s': %s\n", in_path, strerror(errno));
        return 1;
    }

    out = out_path ? open_output(in, out_path) : stdout;
    if (!out)
    {
        fclose(in);
        return 1;
    }

    ret = write_page(in, metadata, out);
    fclose(in);

    if (ferror(out) | fclose(out))
    {
        fprintf(stderr, "[pagen]: error writing '%s'\n", out_path ? out_path : "stdout");
        ret = 1;
    }

    if (verbose && !ret)
        fprintf(stderr, "[pagen]: wrote '%s' -> '%s'\n", in_path, out_path ? out_path : "stdout");

    return ret;
}

static size_t markdown_stem(const char *name)
{
    const char *dot = strrchr(name, '.');

    if (!dot || (strcmp(dot, ".md") && strcmp(dot, ".markdown")))
        return 0;

    return (size_t)(dot - name);
}

static int convert_directory(const char *in_dir, const char *out_dir, FILE *metadata, int verbose)
{
    char in_path[PATH_MAX], out_path[PATH_MAX];
    struct dirent *ent;
    struct stat st;
    size_t stem;
    int is_dir, in_len, out_len, ret = 0;
    DIR *dir = opendir(in_dir);

    if (!dir)
    {
        fprintf(stderr, "[pagen]: cannot open directory '%s': %s\n", in_dir, strerror(errno));
        return 1;
    }

    while ((ent = readdir(dir)))
    {
        if (!strcmp(ent->d_name, ".") || !strcmp(ent->d_name, ".."))
            continue;

        in_len = snprintf(in_path, sizeof(in_path), "%s/%s", in_dir, ent->d_name);
        if (in_len >= (int)sizeof(in_path))
        {
            fprintf(stderr, "[pagen]: path too long in '%s'\n", in_dir);
            ret = 1;
            continue;
        }

        if (stat(in_path, &st))
            continue;

        is_dir = S_ISDIR(st.st_mode);
        stem = markdown_stem(ent->d_name);
        if (!is_dir && (!S_ISREG(st.st_mode) || !stem))
            continue;

        if (is_dir)
            out_len = snprintf(out_path, sizeof(out_path), "%s/%s", out_dir, ent->d_name);
        else
            out_len = snprintf(out_path, sizeof(out_path), "%s/%.*s.html", out_dir, (int)stem, ent->d_name);

        if (out_len >= (int)sizeof(out_path))
        {
            fprintf(stderr, "[pagen]: path too long in '%s'\n", out_dir);
            ret = 1;
            continue;
        }

        if (is_dir)
            ret |= convert_directory(in_path, out_path, metadata, verbose);
        else
            ret |= convert_file(in_path, out_path, metadata, verbose);
    }

    closedir(dir);
    return ret;
}

static void usage(const char *prog, FILE *out)
{
    fprintf(out,
        "usage: %s [OPTION]... [PATH]\n"
        "convert PATH (default or '-': stdin) to html on stdout\n"
        "    -o, --output       writes html to file, or to a directory when --recursive is passed\n"
        "    -r, --recursive    converts every .md and .markdown file under the directory PATH\n"
        "    -m, --metadata     adds the contents of an html file to the page's <head>\n"
        "    -v, --verbose      display where each file was written to\n"
        "        --help         output this help and exit\n"
        "        --version      output version information and exit\n",
        prog);
}

int main(int argc, char **argv)
{
    const char *path, *output = NULL, *metadata_path = NULL;
    FILE *metadata = NULL;
    struct stat st;
    int c, ret, recursive = 0, verbose = 0;

    while ((c = getopt_long(argc, argv, "o:rm:v", options, NULL)) != -1)
    {
        switch (c)
        {
            case 'o':
                output = optarg;
                break;
            case 'r':
                recursive = 1;
                break;
            case 'm':
                metadata_path = optarg;
                break;
            case 'v':
                verbose = 1;
                break;
            case OPT_HELP:
                usage(argv[0], stdout);
                return 0;
            case OPT_VERSION:
                printf("%s v%s, by rax/rxsxyy\n", argv[0], VERSION);
                return 0;
            default:
                usage(argv[0], stderr);
                return 1;
        }
    }

    if (argc - optind > 1)
    {
        usage(argv[0], stderr);
        return 1;
    }

    path = optind < argc ? argv[optind] : "-";

    if (recursive && (stat(path, &st) || !S_ISDIR(st.st_mode)))
    {
        fprintf(stderr, "[pagen]: --recursive requires PATH to be a directory\n");
        return 1;
    }

    if (metadata_path && !(metadata = fopen(metadata_path, "r")))
    {
        fprintf(stderr, "[pagen]: cannot open file '%s': %s\n", metadata_path, strerror(errno));
        return 1;
    }

    if (recursive)
        ret = convert_directory(path, output ? output : path, metadata, verbose);
    else
        ret = convert_file(path, output, metadata, verbose);

    if (metadata)
        fclose(metadata);

    return ret;
}
