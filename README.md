# pagen

pagen is a VERY small and VERY minimal markdown to html converter written in C

## building

```
$ make
$ make install    # installs to /usr/local/bin, change PREFIX to move it
```

or by hand:

```
$ cc -std=c99 -Wall -Wextra pagen.c -o pagen
```

## usage

pagen converts a markdown file to an html page and prints it to the standard output, use `-o` to write it to a file instead

```
$ ./pagen [OPTION]... [PATH]
```

when PATH is missing or `-`, markdown is read from stdin

with `--recursive`, PATH must be a directory. every page is written next to its source with the extension replaced by `.html` (`page.md` becomes `page.html`), or to the directory given to `-o`, keeping the same folder layout

### options

```
-o, --output       writes html to file, or to a directory when --recursive is passed
-r, --recursive    converts every .md and .markdown file under the directory PATH
-m, --metadata     adds the contents of an html file to the page's <head>
-v, --verbose      display where each file was written to
    --help         output usage information and exit
    --version      output version information and exit
```

### metadata

the file passed to `--metadata` is copied as is into the `<head>` of the page, use it for the title, stylesheets, icons and so on:

```
<title>my page</title>
<link rel="stylesheet" href="/style.css">
```

with `--recursive` every page gets the same metadata, so prefer absolute links like `/style.css`, relative ones break for pages in subdirectories

### examples

```
$ ./pagen page.md > page.html
$ ./pagen -m meta.html -o page.html page.md
$ ./pagen -r -v -m meta.html -o site/ notes/
$ cat page.md | ./pagen -o page.html
```

## supported markdown

- headings, from `#` to `######`
- paragraphs, one per line
- **bold**, *italic*, ***both***, ~~strikethrough~~ and `inline code`
- links and images, with an optional title
- lists, both `-` and `1.` style
- fenced code blocks
- horizontal rules with `---`
- line breaks with two trailing spaces or a trailing backslash
- inline html, passed through as is

## license

MIT, see LICENSE

#### try converting this page too!
