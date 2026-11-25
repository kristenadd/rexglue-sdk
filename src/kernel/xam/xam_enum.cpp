/**
 ******************************************************************************
 * Xenia : Xbox 360 Emulator Research Project                                 *
 ******************************************************************************
 * Copyright 2022 Ben Vanik. All rights reserved.                             *
 * Released under the BSD license - see LICENSE in the root for more details. *
 ******************************************************************************
 *
 * @modified    Tom Clay, 2026 - Adapted for ReXGlue runtime
 */

#include <rex/kernel/xam/module.h>
#include <rex/kernel/xam/private.h>
#include <rex/logging.h>
#include <rex/hook.h>
#include <rex/types.h>
#include <rex/string.h>
#include <rex/system/flags.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xenumerator.h>
#include <rex/system/xtypes.h>

#if REX_PLATFORM_WIN32
#include <rex/platform.h>
#endif

#include <fmt/format.h>

REXCVAR_DEFINE_BOOL(xam_enumerate_exhausted_as_success, false, "Kernel",
                    "Report an exhausted XamEnumerate read as SUCCESS with 0 items instead of "
                    "NO_MORE_FILES (Mushihimesama Futari's save code needs this; most titles need "
                    "the error)");

namespace rex {
namespace kernel {
namespace xam {
using namespace rex::system;
using namespace rex::system::xam;

// https://github.com/LestaD/SourceEngine2007/blob/master/se2007/engine/xboxsystem.cpp#L518
uint32_t xeXamEnumerate(uint32_t handle, uint32_t flags, mapped_void buffer_ptr,
                        uint32_t buffer_size, uint32_t* items_returned, uint32_t overlapped_ptr) {
  assert_true(flags == 0);

  auto e = REX_KERNEL_OBJECTS()->LookupObject<XEnumerator>(handle);
  if (!e) {
    return X_ERROR_INVALID_HANDLE;
  }

  auto run = [e, buffer_ptr](uint32_t& extended_error, uint32_t& length) -> X_RESULT {
    X_RESULT result;
    uint32_t item_count = 0;
    if (!buffer_ptr) {
      result = X_ERROR_INVALID_PARAMETER;
    } else {
      result = e->WriteItems(buffer_ptr.guest_address(), buffer_ptr.as<uint8_t*>(), &item_count);
      // Mushihimesama Futari's save/enumerate code treats SUCCESS-with-0-items
      // as its "no more entries, proceed" terminator and treats
      // X_ERROR_NO_MORE_FILES as a FATAL error that aborts the flow. Two cases:
      //   (1) Empty enumerator, first read -> NO_MORE_FILES => the original
      //       first-ever-save-create bug (brand-new profile couldn't save).
      //   (2) Non-empty enumerator (e.g. an existing system save), terminating
      //       read AFTER the items were returned -> NO_MORE_FILES => the REPLAY
      //       save bug: the replay machine enumerates SaveGame content, reads
      //       the existing systemdata.bin item, then the next read returns
      //       NO_MORE_FILES and it aborts ("リプレイデータの保存に失敗しました")
      //       without ever calling XamContentCreate.
      // The earlier fix only covered (1) (gated on e->item_count()==0), which
      // left (2) broken. The title uses SUCCESS+0 as the terminator in BOTH
      // cases (proven: case (1) proceeds correctly once remapped), and real
      // hardware must behave the same since saving works on a 360. So always
      // remap an exhausted read (no items written this call) to SUCCESS+0.
      //
      // This remap is OFF by default (cvar xam_enumerate_exhausted_as_success).
      // Asura's Wrath (43430817) polls its achievement enumerators until it
      // receives NO_MORE_FILES; with the remap it loops forever at start-up
      // (black window). The default is therefore the pass-through behaviour
      // that upstream has. Futari-style titles must set the cvar to true.
      if (REXCVAR_GET(xam_enumerate_exhausted_as_success) && result == X_ERROR_NO_MORE_FILES) {
        result = X_ERROR_SUCCESS;
        item_count = 0;
      }
    }
    extended_error = X_HRESULT_FROM_WIN32(result);
    length = item_count;
    return result;
  };

  if (items_returned) {
    assert_true(!overlapped_ptr);
    uint32_t extended_error;
    uint32_t item_count;
    X_RESULT result = run(extended_error, item_count);
    *items_returned = result == X_ERROR_SUCCESS ? item_count : 0;
    return result;
  } else if (overlapped_ptr) {
    assert_true(!items_returned);
    REX_KERNEL_STATE()->CompleteOverlappedDeferredEx(run, overlapped_ptr);
    return X_ERROR_IO_PENDING;
  } else {
    assert_always();
    return X_ERROR_INVALID_PARAMETER;
  }
}

u32 XamEnumerate_entry(u32 handle, u32 flags, mapped_void buffer, u32 buffer_length,
                       mapped_u32 items_returned, ppc_ptr_t<XAM_OVERLAPPED> overlapped) {
  uint32_t dummy;
  auto result =
      xeXamEnumerate(handle, flags, buffer, buffer_length,
                     !overlapped.guest_address() ? &dummy : nullptr, overlapped.guest_address());
  if (!overlapped && items_returned) {
    *items_returned = dummy;
  }
  return result;
}

u32 XamCreateEnumeratorHandle_entry(u32 unk1, u32 unk2, u32 unk3, u32 unk4, u32 unk5, u32 unk6,
                                    u32 unk7, u32 unk8) {
  return X_ERROR_INVALID_PARAMETER;
}

u32 XamGetPrivateEnumStructureFromHandle_entry(u32 handle, mapped_u32 out_object_ptr) {
  auto e = REX_KERNEL_OBJECTS()->LookupObject<XEnumerator>(handle);
  if (!e) {
    return X_STATUS_INVALID_HANDLE;
  }

  // Caller takes the reference.
  // It's released in ObDereferenceObject.
  e->RetainHandle();

  if (out_object_ptr.guest_address()) {
    *out_object_ptr = e->guest_object();
  }

  return X_STATUS_SUCCESS;
}

}  // namespace xam
}  // namespace kernel
}  // namespace rex

REX_EXPORT(__imp__XamEnumerate, rex::kernel::xam::XamEnumerate_entry)
REX_EXPORT(__imp__XamCreateEnumeratorHandle, rex::kernel::xam::XamCreateEnumeratorHandle_entry)
REX_EXPORT(__imp__XamGetPrivateEnumStructureFromHandle,
           rex::kernel::xam::XamGetPrivateEnumStructureFromHandle_entry)
