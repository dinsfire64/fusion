/* Local libfx2 USB core for multi. The generic descriptor toggle walker is
 * omitted because this target resets its fixed endpoint set directly. */
#include <fx2delay.h>
#include <fx2ints.h>
#include <fx2lib.h>
#include <fx2regs.h>
#include <fx2usb.h>

bool usb_self_powered;
bool usb_remote_wakeup;
uint8_t usb_config_value;

void usb_init(bool disconnect)
{
    usb_remote_wakeup = false;
    usb_config_value = 0;

    ENABLE_USB_AUTOVEC();
    USBIE |= _SUDAV;
    USBIRQ = _SUDAV;
    EA = 1;

    // Take EP0 under firmware control.
    if (!(USBCS & _RENUM))
        USBCS |= _RENUM;

    // If requested, disconnect and wait for the host to discover that.
    if (disconnect)
    {
        USBCS |= _DISCON;
        delay_ms(10);
    }

    // Make sure we're connected.
    USBCS &= ~_DISCON;
}

__xdata volatile uint8_t *EPnCS_for_n(uint8_t n)
{
    switch (n)
    {
    case 0x00:
    case 0x80:
        return &EP0CS;
    case 0x01:
        return &EP1OUTCS;
    case 0x81:
        return &EP1INCS;
    case 0x02:
    case 0x82:
        return &EP2CS;
    case 0x04:
    case 0x84:
        return &EP4CS;
    case 0x06:
    case 0x86:
        return &EP6CS;
    case 0x08:
    case 0x88:
        return &EP8CS;
    default:
        return 0;
    }
}

void isr_SUDAV(void) __interrupt
{
    __xdata struct usb_req_setup *req = (__xdata struct usb_req_setup *)SETUPDAT;
    bool handled = false;

    // The sdcc prologue/epilogue only save/restore DPH0/DPL0, but if DPS is 1, then we would
    // in fact modify DPH1/DPL1 when loading dptr with mov dptr.
    // clang-format off
    __asm
        push _DPS
        mov _DPS, #0
    __endasm;
    // clang-format on

    // Get Descriptor
    if (req->bmRequestType == (USB_RECIP_DEVICE | USB_DIR_IN) && req->bRequest == USB_REQ_GET_DESCRIPTOR)
    {
        enum usb_descriptor type = (enum usb_descriptor)(req->wValue >> 8);
        uint8_t index = req->wValue & 0xff;
        handle_usb_get_descriptor(type, index);
        // Set Configuration
    }
    else if (req->bmRequestType == (USB_RECIP_DEVICE | USB_DIR_OUT) && req->bRequest == USB_REQ_SET_CONFIGURATION)
    {
        if (handle_usb_set_configuration((uint8_t)req->wValue))
        {
            ACK_EP0();
        }
        else
        {
            STALL_EP0();
        }
        // Get Configuration
    }
    else if (req->bmRequestType == (USB_RECIP_DEVICE | USB_TYPE_STANDARD | USB_DIR_IN) &&
             req->bRequest == USB_REQ_GET_CONFIGURATION)
    {
        handle_usb_get_configuration();
        // Set Interface
    }
    else if (req->bmRequestType == (USB_RECIP_IFACE | USB_TYPE_STANDARD | USB_DIR_OUT) &&
             req->bRequest == USB_REQ_SET_INTERFACE)
    {
        if (handle_usb_set_interface((uint8_t)req->wIndex, (uint8_t)req->wValue))
        {
            ACK_EP0();
        }
        else
        {
            STALL_EP0();
        }
        // Get Interface
    }
    else if (req->bmRequestType == (USB_RECIP_IFACE | USB_TYPE_STANDARD | USB_DIR_IN) &&
             req->bRequest == USB_REQ_GET_INTERFACE)
    {
        handle_usb_get_interface((uint8_t)req->wIndex);
        // Set Feature - Device
    }
    else if (req->bmRequestType == (USB_RECIP_DEVICE | USB_TYPE_STANDARD | USB_DIR_OUT) &&
             req->bRequest == USB_REQ_SET_FEATURE)
    {
        if (req->wValue == USB_FEAT_DEVICE_REMOTE_WAKEUP)
        {
            usb_remote_wakeup = true;
            ACK_EP0();
        }
        else if (req->wValue == USB_FEAT_TEST_MODE)
        {
            ACK_EP0();
        }
        // Get Status - Device
    }
    else if (req->bmRequestType == (USB_RECIP_DEVICE | USB_TYPE_STANDARD | USB_DIR_IN) &&
             req->bRequest == USB_REQ_GET_STATUS)
    {
        EP0BUF[0] = (usb_self_powered << 0) | (usb_remote_wakeup << 1);
        EP0BUF[1] = 0;
        SETUP_EP0_BUF(2);
        // Get Status - Interface
    }
    else if (req->bmRequestType == (USB_RECIP_IFACE | USB_TYPE_STANDARD | USB_DIR_IN) &&
             req->bRequest == USB_REQ_GET_STATUS)
    {
        EP0BUF[0] = 0;
        EP0BUF[1] = 0;
        SETUP_EP0_BUF(2);
        // Set Feature - Endpoint
        // Clear Feature - Endpoint
    }
    else if (req->bmRequestType == (USB_RECIP_ENDPT | USB_TYPE_STANDARD | USB_DIR_OUT) &&
             (req->bRequest == USB_REQ_SET_FEATURE || req->bRequest == USB_REQ_CLEAR_FEATURE))
    {
        if (req->wValue == USB_FEAT_ENDPOINT_HALT)
        {
            __xdata volatile uint8_t *EPnCS = EPnCS_for_n(req->wIndex);
            if (EPnCS != 0)
            {
                if (req->bRequest == USB_REQ_SET_FEATURE)
                {
                    *EPnCS |= _STALL;
                    ACK_EP0();
                }
                else
                {
                    if (handle_usb_clear_endpoint_halt((uint8_t)req->wIndex))
                    {
                        *EPnCS &= ~_STALL;
                        TOGCTL = (req->wIndex & 0x0f) | ((req->wIndex & 0x80) >> 3);
                        TOGCTL |= _R;
                    }
                }
            }
        }
        // Get Status - Endpoint
    }
    else if (req->bmRequestType == (USB_RECIP_ENDPT | USB_TYPE_STANDARD | USB_DIR_IN) &&
             req->bRequest == USB_REQ_GET_STATUS)
    {
        __xdata volatile uint8_t *EPnCS = EPnCS_for_n(req->wIndex);
        if (EPnCS != 0)
        {
            EP0BUF[0] = ((*EPnCS & _STALL) != 0);
            EP0BUF[1] = 0;
            SETUP_EP0_BUF(2);
        }
    }
    else
    {
        handle_usb_setup(req);
    }

    CLEAR_USB_IRQ();
    USBIRQ = _SUDAV;

    // clang-format off
    __asm
        pop _DPS
    __endasm;
    // clang-format on
}
