#!/usr/bin/perl
# Portable timeout: timeout.pl SECONDS CMD [ARGS...]
# The alarm survives exec, so SIGALRM kills CMD when time runs out.
use strict;
use warnings;
my $secs = shift @ARGV;
die "usage: timeout.pl SECONDS CMD [ARGS...]\n" unless defined $secs && @ARGV;
alarm $secs;
exec { $ARGV[0] } @ARGV or die "timeout.pl: cannot run $ARGV[0]: $!\n";
