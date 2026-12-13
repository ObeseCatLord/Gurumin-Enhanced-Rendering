// LiveSplit autosplitter for Gurumin with Gurumin Enhanced Rendering 1.19 or newer.
// It follows the mod's speedrun timer (SpeedrunTimer=1 or 2 in GuruminModern.ini):
// start when Parin's name is confirmed, split at every stage clear point (or every
// area change with SpeedrunSplits=1), end at Pino's "great" line before the credits.
// The mod keeps the run in a block inside its d3d9.dll that starts with the bytes
// "GuruminLiveSplit"; see src/speedrun.hpp (LiveSplitBlock).
state("game") {}
state("gurumin") {}

startup {
    settings.Add("reset", true, "Reset when the run is abandoned (back to the title screen)");
    settings.Add("gameTime", false, "Use the mod's timer as Game Time");
    vars.SignatureTarget = new SigScanTarget(0, "47 75 72 75 6D 69 6E 4C 69 76 65 53 70 6C 69 74");
}

init {
    vars.Block = IntPtr.Zero;
    vars.PendingStart = false;
    vars.Watchers = new MemoryWatcherList();
    vars.NextSearch = DateTime.MinValue;

    // Other games are called game.exe too, so search again only every two seconds.
    vars.FindBlock = (Func<bool>)(() => {
        if (DateTime.Now < vars.NextSearch)
            return false;
        vars.NextSearch = DateTime.Now.AddSeconds(2);
        string gameFolder = Path.GetDirectoryName(game.MainModule.FileName);
        var modDll = game.ModulesWow64Safe().FirstOrDefault(m =>
            m.ModuleName.Equals("d3d9.dll", StringComparison.OrdinalIgnoreCase) &&
            Path.GetDirectoryName(m.FileName).Equals(gameFolder, StringComparison.OrdinalIgnoreCase));
        if (modDll == null)
            return false;
        var scanner = new SignatureScanner(game, modDll.BaseAddress, modDll.ModuleMemorySize);
        IntPtr block = scanner.Scan(vars.SignatureTarget);
        if (block == IntPtr.Zero)
            return false;
        vars.Block = block;
        vars.Version = new MemoryWatcher<int>(block + 16);
        vars.RunState = new MemoryWatcher<int>(block + 20);
        vars.Splits = new MemoryWatcher<int>(block + 24);
        vars.RunNumber = new MemoryWatcher<int>(block + 28);
        vars.Elapsed = new MemoryWatcher<double>(block + 32);
        vars.Watchers = new MemoryWatcherList { vars.Version, vars.RunState, vars.Splits, vars.RunNumber, vars.Elapsed };
        vars.Watchers.UpdateAll(game);
        print("Gurumin: found the mod's timer at 0x" + block.ToString("X"));
        return true;
    });
}

update {
    if (vars.Block == IntPtr.Zero && !vars.FindBlock())
        return false;
    vars.Watchers.UpdateAll(game);
    if (vars.RunNumber.Changed && vars.RunState.Current == 1)
        vars.PendingStart = true;
}

start {
    if (!vars.PendingStart)
        return false;
    vars.PendingStart = false;
    return true;
}

split {
    bool newSplit = vars.Splits.Current > vars.Splits.Old && vars.RunState.Current == 1;
    bool finished = vars.RunState.Old == 1 && vars.RunState.Current == 2;
    return newSplit || finished;
}

reset {
    bool abandoned = vars.RunState.Old == 1 && vars.RunState.Current == 0;
    return (settings["reset"] && abandoned) || vars.PendingStart;
}

isLoading {
    return settings["gameTime"];
}

gameTime {
    if (settings["gameTime"])
        return TimeSpan.FromSeconds(vars.Elapsed.Current);
}
