# fish completion for shade

set -l cmds list get set up down dim restore

function __shade_targets
    shade list 2>/dev/null | string replace -r '^(\S+)\s+(\S+).*' '$1\t$2'
    printf '%s\t%s\n' kbd 'keyboard backlight' displays 'backlights and monitors' all 'every device'
end

function __shade_wants_target
    set -l args (commandline -opc)
    set -e args[1]
    set -l words
    set -l skip 0
    for a in $args
        if test $skip = 1
            set skip 0
        else if test "$a" = -t
            set skip 1
        else if not string match -q -- '-*' $a
            set -a words $a
        end
    end
    test (count $words) -ge 1; or return 1
    switch $words[1]
        case get restore
            return 0
        case set up down dim
            test (count $words) -ge 2
        case '*'
            return 1
    end
end

complete -c shade -f
complete -c shade -s q -d 'Print nothing'
complete -c shade -s f -d 'Read monitors from the monitor, not the cache'
complete -c shade -s t -x -d 'Fade over MS milliseconds'
complete -c shade -s v -d 'Print the version'
complete -c shade -n "not __fish_seen_subcommand_from $cmds" -a list    -d 'Every device and its level'
complete -c shade -n "not __fish_seen_subcommand_from $cmds" -a get     -d 'Print the level'
complete -c shade -n "not __fish_seen_subcommand_from $cmds" -a set     -d 'Set the level'
complete -c shade -n "not __fish_seen_subcommand_from $cmds" -a up      -d 'Raise the level'
complete -c shade -n "not __fish_seen_subcommand_from $cmds" -a down    -d 'Lower the level'
complete -c shade -n "not __fish_seen_subcommand_from $cmds" -a dim     -d 'Lower and save the level'
complete -c shade -n "not __fish_seen_subcommand_from $cmds" -a restore -d 'Put back the saved level'
complete -c shade -n __shade_wants_target -a '(__shade_targets)'
