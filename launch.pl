# HSR Preview App Patch, direct launch in an existing ARM64 bottle.
if (!defined($ux_app) && @args && @wine_args >= 3 &&
    defined($ENV{WINEWRAPPER}) && $wine_args[0] eq $ENV{WINEWRAPPER} &&
    $wine_args[-1] eq "--" && ($wine_args[-2] eq "--run" || $wine_args[-2] eq "--start") &&
    $args[0] =~ m{(?:^|[\\/])StarRail[.]exe\z}i &&
    $cxconfig->get("Bottle", "WineArch", "win64") eq "arm64" &&
    !-e "$ENV{WINEPREFIX}/.hsr-preview-patch.json")
{
    my $hsr = "$ENV{CX_ROOT}/lib/hsr/hsr-run";
    exec {$hsr} $hsr, "session", scalar(@wine_args), $cmd, @wine_args, @args
    or cxerr("unable to start HSR Preview App Patch: $!\n");
    exit 1;
}
