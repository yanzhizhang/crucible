// qtapi_abi.hpp: the minimal class layouts pmhost needs from PM's libqtapi.so build (IPolicy, IStockMD), written from
// PM's own vtables (nm / objdump on the exec copy), not copied from a vendor header. Every virtual must sit in the slot
// PM's build has it in: one missing or extra entry shifts every later call to a different function without any error.
//
// NOT CALIBRATED YET: the slot order, OFFLINE_MODE entries (Start / Finished / Next) and the factory symbol are being
// read from PM's libqtapi.so on 22. Until then this header refuses to compile.
#pragma once
#error "qtapi_abi.hpp: fill in the vtable layouts from PM's libqtapi.so (see the comment above) before building pmhost"
