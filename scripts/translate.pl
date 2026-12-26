#!/usr/bin/env perl
#
# Translate files in place, together with their names.
#
# Usage: translate.pl <translations file> <file>...
#
# Fails if a translation is never used, or if a file still has accented letters afterwards.
use strict;
use warnings;
use utf8;
use open ':std', ':encoding(UTF-8)';

sub read_file {
    my ($path) = @_;

    open(my $file, '<:raw:encoding(UTF-8)', $path) or die "$path: $!\n";
    local $/;

    return scalar <$file>;
}

sub write_file {
    my ($path, $text) = @_;

    open(my $file, '>:raw:encoding(UTF-8)', $path) or die "$path: $!\n";
    print {$file} $text;
    close($file) or die "$path: $!\n";
}

sub read_translations {
    my ($path) = @_;
    my %translations;

    for my $line (split /\n/, read_file($path)) {
        next if $line =~ /^(#|$)/;

        my ($original, $translation) = split / => /, $line, 2;
        die "no translation: $line\n" unless defined $translation;

        $translations{$original} = $translation;
    }

    return %translations;
}

my ($translations_path, @paths) = @ARGV;
my %translations = read_translations($translations_path);
my %unused = %translations;
my $pattern = join '|', map { quotemeta } sort { length $b <=> length $a } keys %translations;

sub translate {
    my ($text) = @_;

    $text =~ s/($pattern)/delete $unused{$1}; $translations{$1}/ge;

    return $text;
}

for my $path (@paths) {
    my $text = translate(read_file($path));
    die "$path: not translated: $1\n" if $text =~ /(.*[^\x00-\x7F\x{FEFF}].*)/;

    my ($folder, $name) = $path =~ m{^(.*/)([^/]+)$};
    unlink $path;
    write_file($folder . translate($name), $text);
}

die join("\n", 'never used:', sort keys %unused), "\n" if %unused;
