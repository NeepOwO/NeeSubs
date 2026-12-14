using System;
using System.Runtime.InteropServices;

// Windows Core Audio, x64 only. Keep the COM methods in vtable order.
internal static class Endpoint {
    [ComImport, Guid("A95664D2-9614-4F35-A746-DE8DB63617E6"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface Enumerator {
        void EnumAudioEndpoints(int flow, uint mask, out Devices devices);
    }
    [ComImport, Guid("0BD7A1BE-7A1A-44DB-8397-CC5392387B5E"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface Devices {
        void GetCount(out uint count);
        void Item(uint index, out Device device);
    }
    [ComImport, Guid("D666063F-1587-4E43-81F1-B948E807363F"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface Device {
        void Activate();
        void OpenPropertyStore(uint access, out Store store);
    }
    [ComImport, Guid("886D8EEB-8CF2-4446-8D02-CDBA1DBDCF99"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface Store {
        void GetCount();
        void GetAt();
        void GetValue(ref Key key, out Value value);
    }
    [StructLayout(LayoutKind.Sequential)]
    struct Key {
        public Guid group;
        public uint pid;
        public Key(string guid, uint id) { group = new Guid(guid); pid = id; }
    }
    [StructLayout(LayoutKind.Explicit, Size=24)]
    struct Value {
        [FieldOffset(0)] public ushort type;
        [FieldOffset(8)] public IntPtr text;
    }
    [DllImport("ole32.dll")] static extern int PropVariantClear(ref Value value);
    static readonly Key adapter = new Key("026E516E-B814-414B-83CD-856D6FEF4822", 2);
    static readonly Key friendly = new Key("A45C254E-DF1C-4EFD-8020-67D146A850E0", 14);
    static string Read(Store store, Key key) {
        Value v;
        store.GetValue(ref key, out v);
        try { return v.type == 31 ? Marshal.PtrToStringUni(v.text) : ""; }
        finally { PropVariantClear(ref v); }
    }
    static Device Find() {
        var e = (Enumerator)Activator.CreateInstance(Type.GetTypeFromCLSID(new Guid("BCDE0395-E52F-467C-8E3D-C4579291692E")));
        Devices devices;
        e.EnumAudioEndpoints(1, 3, out devices); // capture only, active or disabled
        uint count;
        devices.GetCount(out count);
        for (uint i=0; i<count; i++) {
            Device d;
            devices.Item(i, out d);
            Store s;
            d.OpenPropertyStore(0, out s);
            string name = Read(s, adapter);
            if (name != "VB-Audio Virtual Cable") continue;
            return d;
        }
        return null;
    }
    public static string Name() {
        Device d = Find();
        if (d == null) return null;
        Store s;
        d.OpenPropertyStore(0, out s);
        return Read(s, friendly);
    }
}
