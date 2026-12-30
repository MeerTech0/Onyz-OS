using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Threading;

namespace WildOS.Guest
{
    // What in Windows is updating itself right now, for the loading window of
    // an app that is slow to open: an Edge or Windows update can keep the
    // virtual PC's processors and disk busy for minutes.
    static class Updates
    {
        // Updaters that sit idle for hours count only while they work: this
        // much processor time within the sample.
        const int SampleMs = 1000;
        const int BusyMs = 200;

        static readonly string[] Programs =
            { "TiWorker", "setup", "MicrosoftEdgeUpdate", "OneDriveSetup", "OfficeClickToRun", "MpSigStub" };

        // The product an updater belongs to, in the name people know it by,
        // or null for a program that only shares its file name ("setup").
        static string Product(string program, uint pid)
        {
            switch (program)
            {
                case "TiWorker": return "Windows";
                case "MicrosoftEdgeUpdate": return "Microsoft Edge";
                case "OneDriveSetup": return "OneDrive";
                case "OfficeClickToRun": return "Microsoft Office";
                case "MpSigStub": return "Microsoft Defender";
            }
            string path = Windows.ImagePath(pid);
            return path != null && path.IndexOf(@"\Microsoft\EdgeUpdate\", StringComparison.OrdinalIgnoreCase) >= 0
                ? "Microsoft Edge" : null;
        }

        static Dictionary<uint, long> Times(Dictionary<uint, string> products)
        {
            var times = new Dictionary<uint, long>();
            foreach (string program in Programs)
            {
                foreach (var p in Process.GetProcessesByName(program))
                {
                    uint pid = (uint)p.Id;
                    string product = Product(program, pid);
                    if (product == null) continue;
                    products[pid] = product;
                    times[pid] = Stuck.CpuMs(pid);
                }
            }
            return times;
        }

        public static List<object> Running()
        {
            var products = new Dictionary<uint, string>();
            var before = Times(products);
            var busy = new List<object>();
            if (before.Count == 0) return busy;
            Thread.Sleep(SampleMs);
            foreach (var now in Times(products))
            {
                long then;
                before.TryGetValue(now.Key, out then);
                string product = products[now.Key];
                if (now.Value - then >= BusyMs && !busy.Contains(product)) busy.Add(product);
            }
            return busy;
        }
    }
}
