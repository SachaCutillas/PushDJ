#include "Push2Display.h"

#if PUSHDJ_HAS_LIBUSB
 #include <libusb.h>
#endif

namespace pushdj
{
    static constexpr juce::uint16 ABLETON_VENDOR_ID = 0x2982;
    static constexpr juce::uint16 PUSH2_PRODUCT_ID = 0x1967;
    static constexpr unsigned char PUSH2_BULK_EP_OUT = 0x01;

    Push2Display::Push2Display() : juce::Thread ("Push2 display")
    {
        pending.assign ((size_t) (lineBytes * height), 0);
        sending.assign ((size_t) (lineBytes * height), 0);
       #if PUSHDJ_HAS_LIBUSB
        libusb_context* c = nullptr;
        if (! isTestProcessForPush() && libusb_init (&c) == 0) { ctx = c; startThread (juce::Thread::Priority::normal); }
       #endif
    }

    Push2Display::~Push2Display()
    {
        blank();
        juce::Thread::sleep (60);
        stopThread (3000);
        close();
       #if PUSHDJ_HAS_LIBUSB
        if (ctx != nullptr) libusb_exit ((libusb_context*) ctx);
       #endif
    }

    void Push2Display::submit (const juce::Image& img)
    {
        const juce::Image::BitmapData bd (img, juce::Image::BitmapData::readOnly);
        const juce::ScopedLock sl (frameLock);
        static const juce::uint8 mask[4] = { 0xE7, 0xF3, 0xE7, 0xFF };
        for (int y = 0; y < height; ++y)
        {
            juce::uint8* line = pending.data() + (size_t) (y * lineBytes);
            const auto* px = reinterpret_cast<const juce::PixelARGB*> (bd.getLinePointer (y));
            for (int x = 0; x < width; ++x)
            {
                const auto& c = px[x];
                const juce::uint16 v = (juce::uint16) (((c.getBlue() >> 3) << 11) | ((c.getGreen() >> 2) << 5) | (c.getRed() >> 3));
                line[x * 2] = (juce::uint8) (v & 0xff);
                line[x * 2 + 1] = (juce::uint8) (v >> 8);
            }
            for (int i = width * 2; i < lineBytes; ++i) line[i] = 0;
            for (int i = 0; i < lineBytes; ++i) line[i] ^= mask[i & 3];
        }
        hasFrame = true;
    }

    void Push2Display::blank()
    {
        juce::Image img (juce::Image::ARGB, width, height, true);
        submit (img);
    }

    bool Push2Display::open()
    {
       #if PUSHDJ_HAS_LIBUSB
        auto* h = libusb_open_device_with_vid_pid ((libusb_context*) ctx, ABLETON_VENDOR_ID, PUSH2_PRODUCT_ID);
        if (h == nullptr) { if (lastOpenError != 1) pushLog ("ecran : Push introuvable en USB"); lastOpenError = 1; return false; }
        if (const int r = libusb_claim_interface (h, 0); r < 0)
        {
            if (lastOpenError != 2) pushLog ("ecran : interface USB occupee (libusb " + juce::String (r) + ", une autre application ou une instance qui se ferme ?) - nouvel essai toutes les 1,5 s");
            lastOpenError = 2;
            libusb_close (h);
            return false;
        }
        handle = h;
        connected = true;
        lastOpenError = 0;
        pushLog ("ecran : connecte");
        return true;
       #else
        return false;
       #endif
    }

    void Push2Display::close()
    {
       #if PUSHDJ_HAS_LIBUSB
        if (handle != nullptr)
        {
            libusb_release_interface ((libusb_device_handle*) handle, 0);
            libusb_close ((libusb_device_handle*) handle);
        }
       #endif
        handle = nullptr;
        connected = false;
    }

    void Push2Display::run()
    {
       #if PUSHDJ_HAS_LIBUSB
        unsigned char header[16] = { 0xFF, 0xCC, 0xAA, 0x88, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
        while (! threadShouldExit())
        {
            if (handle == nullptr)
            {
                if (! open()) { wait (1500); continue; }
            }
            {
                const juce::ScopedLock sl (frameLock);
                if (hasFrame) { sending = pending; hasFrame = false; }
            }
            auto* h = (libusb_device_handle*) handle;
            int transferred = 0;
            bool ok = libusb_bulk_transfer (h, PUSH2_BULK_EP_OUT, header, 16, &transferred, 1000) == 0;
            const int chunk = 16384;
            for (int off = 0; ok && off < (int) sending.size(); off += chunk)
            {
                const int len = std::min (chunk, (int) sending.size() - off);
                ok = libusb_bulk_transfer (h, PUSH2_BULK_EP_OUT, sending.data() + off, len, &transferred, 1000) == 0;
            }
            if (! ok) { pushLog ("ecran : envoi d'image en echec, reconnexion"); close(); wait (1000); continue; }
            wait (25);   // ~35 images/s (l'écran répète la dernière image)
        }
       #endif
    }
}
