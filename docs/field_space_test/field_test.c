/* FIELD$ with a space as a delimiter: today's code and the two fixes in
   FIELD_Space_Delimiter_Proposal.md, run on a PC.

   field_now() is fun_field() and scan_for_delimiter() from core/Functions.c
   (main at 9e1e5b7), with only the MMBasic argument handling taken out.
   field_strict() is fix A and field_words() fix B, both with scan_fixed().

   Input, one case a line: nbr<TAB>string<TAB>delims<TAB>quotes, each string
   in hex, "-" for an argument left out.  Output: the three answers in hex.
   Each string is copied into a block of exactly its own size, so that
   -fsanitize=address sees any read past its end.

   Build: gcc -O1 -g -Wall -o /tmp/field_test field_test.c
          gcc -O1 -g -fsanitize=address,undefined -fsanitize-recover=address -o /tmp/field_asan field_test.c
   Used by run.py in this folder. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define true 1
#define false 0

/* ---- verbatim from core/Functions.c ------------------------------------ */
static int MInStr(char *srch, char c)
{
	int i;
	for (i = 1; i <= *(unsigned char *)srch; i++)
		if (c == srch[i])
			return true;
	return false;
}

static int scan_for_delimiter(int start, unsigned char *p, unsigned char *delims, unsigned char *quotes)
{
	int i;
	unsigned char qidx;
	for (i = start; i <= *(unsigned char *)p && !MInStr((char *)delims, (char)p[i]); i++)
	{
		if (MInStr((char *)quotes, (char)p[i]))
		{ // if we have a quote
			qidx = p[i];
			i++; // step over the opening quote
			while (i < *(unsigned char *)p && p[i] != qidx)
				i++; // skip the quoted text
		}
	}
	return i;
}

/* fun_field() after its arguments have been read: p, fnbr, delims, quotes */
static void field_now(unsigned char *p, int fnbr, unsigned char *delims, unsigned char *quotes, unsigned char *sret)
{
	int i, j, k;
	*sret = 0; // GetTempStrMemory() hands back cleared memory
	i = 1;
	while (--fnbr > 0)
	{
		i = scan_for_delimiter(i, p, delims, quotes);
		if (i > *p)
			return;
		i++; // step over the delimiter
	}
	while (p[i] == ' ')
		i++;									  // trim leading spaces
	j = scan_for_delimiter(i, p, delims, quotes); // find the end of the field
	*sret = k = j - i;
	for (j = 1; j <= k; j++, i++)
		sret[j] = p[i]; // copy to the return string
	for (k = *sret; k > 0 && sret[k] == ' '; k--)
		; // trim trailing spaces
	*sret = k;
}
/* ---- end of the verbatim part ------------------------------------------ */

/* scan_for_delimiter() with its one fix: an opening quote as the string's
   last character took the end one past the string, and FIELD$ returned the
   byte after it */
static int scan_fixed(int start, unsigned char *p, unsigned char *delims, unsigned char *quotes)
{
	int i = scan_for_delimiter(start, p, delims, quotes);
	return i > *p ? *p + 1 : i;
}

/* Fix A: when a space is a delimiter, every space is one, as a comma is */
static void field_strict(unsigned char *p, int fnbr, unsigned char *delims, unsigned char *quotes, unsigned char *sret)
{
	int i, j, k, len = *p;
	int space = MInStr((char *)delims, ' ');
	*sret = 0;
	i = 1;
	while (--fnbr > 0)
	{
		i = scan_fixed(i, p, delims, quotes);
		if (i > len)
			return;
		i++;
	}
	if (!space)
		while (i <= len && p[i] == ' ')
			i++;
	j = scan_fixed(i, p, delims, quotes);
	*sret = k = j - i;
	for (j = 1; j <= k; j++, i++)
		sret[j] = p[i];
	for (k = *sret; k > 0 && sret[k] == ' '; k--)
		;
	*sret = k;
}

/* Fix B: when a space is a delimiter, a run of spaces is one delimiter,
   spaces at the start or end are not fields, and spaces next to another
   delimiter belong to it */
static void field_words(unsigned char *p, int fnbr, unsigned char *delims, unsigned char *quotes, unsigned char *sret)
{
	int i, j, k, len = *p;
	int words = MInStr((char *)delims, ' ');
	*sret = 0;
	i = 1;
	if (words)
		while (i <= len && p[i] == ' ')
			i++; // spaces at the start are not a field
	while (--fnbr > 0)
	{
		i = scan_fixed(i, p, delims, quotes);
		if (i > len)
			return;
		i++; // step over the delimiter
		if (words)
		{
			if (p[i - 1] == ' ')
			{
				while (i <= len && p[i] == ' ')
					i++; // the rest of a run of spaces
				if (i <= len && MInStr((char *)delims, (char)p[i]))
					i++; // one other delimiter after them
			}
			while (i <= len && p[i] == ' ')
				i++; // and the spaces after that
		}
	}
	while (i <= len && p[i] == ' ')
		i++;									  // trim leading spaces
	j = scan_fixed(i, p, delims, quotes); // find the end of the field
	*sret = k = j - i;
	for (j = 1; j <= k; j++, i++)
		sret[j] = p[i]; // copy to the return string
	for (k = *sret; k > 0 && sret[k] == ' '; k--)
		; // trim trailing spaces
	*sret = k;
}

/* an MMBasic string from hex, in a block of exactly its size */
static unsigned char *mmstr(const char *hex)
{
	int n = (int)strlen(hex) / 2, i;
	unsigned char *s = malloc(n + 1);
	s[0] = (unsigned char)n;
	for (i = 0; i < n; i++)
	{
		unsigned v;
		sscanf(hex + 2 * i, "%2x", &v);
		s[i + 1] = (unsigned char)v;
	}
	return s;
}

static void put(unsigned char *s)
{
	int i;
	putchar('\t');
	if (*s == 0)
		putchar('-');
	for (i = 1; i <= *s; i++)
		printf("%02x", s[i]);
}

int main(int argc, char **argv)
{
	char line[4096];
	const char *only = argc > 1 ? argv[1] : "now,strict,words";
	while (fgets(line, sizeof line, stdin))
	{
		char *f[4];
		int n = 0;
		unsigned char *p, *d, *q, *dd = NULL, *qq = NULL, sret[256];
		for (char *t = strtok(line, "\t\r\n"); t && n < 4; t = strtok(NULL, "\t\r\n"))
			f[n++] = t;
		if (n < 4)
			continue;
		p = mmstr(strcmp(f[1], "-") ? f[1] : "");
		d = strcmp(f[2], "-") ? (dd = mmstr(f[2])) : (unsigned char *)"\1,"; // the defaults are fun_field's
		q = strcmp(f[3], "-") ? (qq = mmstr(f[3])) : (unsigned char *)"\0";
		printf("%s", f[0]);
		if (strstr(only, "now"))
			field_now(p, atoi(f[0]), d, q, sret), put(sret);
		if (strstr(only, "strict"))
			field_strict(p, atoi(f[0]), d, q, sret), put(sret);
		if (strstr(only, "words"))
			field_words(p, atoi(f[0]), d, q, sret), put(sret);
		putchar('\n');
		free(p);
		free(dd);
		free(qq);
	}
	return 0;
}
