#include "ScannerDevice.h"

#include "SecureMemory.h"

#include <QCoreApplication>
#include <QImage>

#include <windows.h>
#include <objbase.h>
#include <propidl.h>
#include <shlwapi.h>
#include <sti.h>
#include <wia.h>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

// Size of A4 paper in inches
static const double PAPER_WIDTH = 8.27;
static const double PAPER_HEIGHT = 11.69;
// Largest picture of one page, in bytes
static const quint64 MAX_PAGE_SIZE = 400ULL * 1024 * 1024;

/*
 * Explains an error of a scanner.
 *
 * Parameters:
 * - result: Error of Windows.
 *
 * Returns: Text for the user.
 */
static QString errorText(HRESULT result)
{
    switch (result)
    {
    case WIA_ERROR_PAPER_EMPTY:
        return QCoreApplication::translate("Scanner", "There is no paper in the document feeder.");

    case WIA_ERROR_PAPER_JAM:
    case WIA_ERROR_PAPER_PROBLEM:
        return QCoreApplication::translate("Scanner", "The paper is jammed in the scanner.");

    case WIA_ERROR_COVER_OPEN:
        return QCoreApplication::translate("Scanner", "The cover of the scanner is open.");

    case WIA_ERROR_BUSY:
    case WIA_ERROR_DEVICE_LOCKED:
        return QCoreApplication::translate("Scanner", "The scanner is used by another program.");

    case WIA_ERROR_WARMING_UP:
        return QCoreApplication::translate("Scanner", "The scanner is warming up. Try again in a moment.");

    case WIA_ERROR_OFFLINE:
    case WIA_ERROR_DEVICE_COMMUNICATION:
    case WIA_S_NO_DEVICE_AVAILABLE:
        return QCoreApplication::translate("Scanner", "The scanner does not answer. Check that it is turned on and connected.");

    default:
        return QCoreApplication::translate("Scanner", "The scanner reports an error (0x%1).").arg(static_cast<quint32>(result), 8, 16, QLatin1Char('0'));
    }
}

/*
 * Reads a number of a scanner.
 *
 * Parameters:
 * - store_ptr: Properties.
 * - id: Property.
 * - fallback: Result when it cannot be read.
 *
 * Returns: Value.
 */
static LONG readNumber(IWiaPropertyStorage *store_ptr, PROPID id, LONG fallback)
{
    PROPSPEC spec = {};
    spec.ulKind = PRSPEC_PROPID;
    spec.propid = id;
    PROPVARIANT value;
    PropVariantInit(&value);
    const HRESULT result = store_ptr->ReadMultiple(1, &spec, &value);
    const LONG number = result == S_OK && value.vt == VT_I4 ? value.lVal : fallback;
    PropVariantClear(&value);

    return number;
}

/*
 * Reads a text of a scanner.
 *
 * Parameters:
 * - store_ptr: Properties.
 * - id: Property.
 *
 * Returns: Text, empty when it cannot be read.
 */
static QString readText(IWiaPropertyStorage *store_ptr, PROPID id)
{
    PROPSPEC spec = {};
    spec.ulKind = PRSPEC_PROPID;
    spec.propid = id;
    PROPVARIANT value;
    PropVariantInit(&value);
    const HRESULT result = store_ptr->ReadMultiple(1, &spec, &value);
    const QString text = result == S_OK && value.vt == VT_BSTR ? QString::fromWCharArray(value.bstrVal) : QString();
    PropVariantClear(&value);

    return text;
}

/*
 * Changes a number of a scanner.
 *
 * Parameters:
 * - store_ptr: Properties.
 * - id: Property.
 * - number: Value.
 *
 * Returns: Result of Windows.
 */
static HRESULT writeNumber(IWiaPropertyStorage *store_ptr, PROPID id, LONG number)
{
    PROPSPEC spec = {};
    spec.ulKind = PRSPEC_PROPID;
    spec.propid = id;
    PROPVARIANT value;
    PropVariantInit(&value);
    value.vt = VT_I4;
    value.lVal = number;

    return store_ptr->WriteMultiple(1, &spec, &value, WIA_IPA_FIRST);
}

/*
 * Reads the largest value a scanner accepts.
 *
 * Parameters:
 * - store_ptr: Properties.
 * - id: Property.
 * - fallback: Result when there is no limit.
 *
 * Returns: Largest value.
 */
static LONG largestNumber(IWiaPropertyStorage *store_ptr, PROPID id, LONG fallback)
{
    PROPSPEC spec = {};
    spec.ulKind = PRSPEC_PROPID;
    spec.propid = id;
    ULONG flags = 0;
    PROPVARIANT limits;
    PropVariantInit(&limits);
    const HRESULT result = store_ptr->GetPropertyAttributes(1, &spec, &flags, &limits);
    const bool isRange = result == S_OK && (flags & WIA_PROP_RANGE) != 0 && limits.vt == (VT_VECTOR | VT_I4) && limits.cal.cElems > WIA_RANGE_MAX;
    const LONG number = isRange ? limits.cal.pElems[WIA_RANGE_MAX] : fallback;
    PropVariantClear(&limits);

    return number;
}

// Receives the pages of a scanner in memory
class PageReceiver : public IWiaTransferCallback
{
public:
    /*
     * Creates the receiver with one reference.
     *
     * Parameters:
     * - job: Receives the pages.
     * - dpi: Resolution the scanner uses.
     */
    PageReceiver(ScanJob &job, int dpi)
        : m_references(1)
        , m_job(job)
        , m_dpi(dpi)
    {
    }

    virtual ~PageReceiver() = default;

    /* See IUnknown. */
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void **object_ptr_ptr) override
    {
        if (id != IID_IUnknown && id != IID_IWiaTransferCallback)
        {
            *object_ptr_ptr = nullptr;

            return E_NOINTERFACE;
        }

        *object_ptr_ptr = static_cast<IWiaTransferCallback *>(this);
        AddRef();

        return S_OK;
    }

    /* See IUnknown. */
    ULONG STDMETHODCALLTYPE AddRef() override
    {
        return static_cast<ULONG>(InterlockedIncrement(&m_references));
    }

    /* See IUnknown. */
    ULONG STDMETHODCALLTYPE Release() override
    {
        const LONG left = InterlockedDecrement(&m_references);

        if (left == 0)
        {
            delete this;
        }

        return static_cast<ULONG>(left);
    }

    /*
     * Follows the scan.
     *
     * Parameters:
     * - params_ptr: Progress.
     *
     * Returns: S_FALSE to stop the scan.
     */
    HRESULT STDMETHODCALLTYPE TransferCallback(LONG, WiaTransferParams *params_ptr) override
    {
        if (params_ptr != nullptr && params_ptr->lMessage == WIA_TRANSFER_MSG_END_OF_STREAM)
        {
            finishPage();
        }

        return m_job.cancelled ? S_FALSE : S_OK;
    }

    /*
     * Gives the scanner memory for the next page.
     *
     * Parameters:
     * - stream_ptr_ptr: Receives the memory.
     *
     * Returns: Result.
     */
    HRESULT STDMETHODCALLTYPE GetNextStream(LONG, BSTR, BSTR, IStream **stream_ptr_ptr) override
    {
        *stream_ptr_ptr = nullptr;

        if (m_job.cancelled)
        {
            return S_FALSE;
        }

        finishPage();
        m_stream_ptr.Attach(SHCreateMemStream(nullptr, 0));

        return m_stream_ptr == nullptr ? E_OUTOFMEMORY : m_stream_ptr.CopyTo(stream_ptr_ptr);
    }

    /*
     * Reads the page received last and compresses it at once: raw pages are large.
     */
    void finishPage()
    {
        if (m_stream_ptr == nullptr)
        {
            return;
        }

        STATSTG state = {};
        QByteArray raw;

        if (!m_job.cancelled && SUCCEEDED(m_stream_ptr->Stat(&state, STATFLAG_NONAME)) && state.cbSize.QuadPart > 0
            && state.cbSize.QuadPart <= MAX_PAGE_SIZE)
        {
            raw.resize(static_cast<qsizetype>(state.cbSize.QuadPart));
            ULONG count = 0;
            m_stream_ptr->Seek(LARGE_INTEGER {}, STREAM_SEEK_SET, nullptr);

            if (FAILED(m_stream_ptr->Read(raw.data(), static_cast<ULONG>(raw.size()), &count)))
            {
                count = 0;
            }

            const ScanPage page = ScanDocument::page(QImage::fromData(QByteArrayView(raw.constData(), count), "BMP"), m_dpi);

            if (!page.jpeg.isEmpty())
            {
                m_job.pages.append(page);
            }
        }

        SecureMemory::wipe(raw);
        m_stream_ptr.Reset();
    }

private:
    // Number of owners
    LONG m_references;
    // Receives the pages
    ScanJob &m_job;
    // Resolution
    int m_dpi;
    // Page being received
    ComPtr<IStream> m_stream_ptr;
};

/*
 * Lists the scanners. Windows knows them, so no scanner is contacted.
 *
 * Parameters:
 * - manager_ptr: Device manager of Windows.
 * - job: Receives the scanners.
 */
static void listDevices(IWiaDevMgr2 *manager_ptr, ScanJob &job)
{
    ComPtr<IEnumWIA_DEV_INFO> list_ptr;

    if (FAILED(manager_ptr->EnumDeviceInfo(WIA_DEVINFO_ENUM_LOCAL, &list_ptr)) || list_ptr == nullptr)
    {
        return;
    }

    ComPtr<IWiaPropertyStorage> store_ptr;

    while (list_ptr->Next(1, store_ptr.ReleaseAndGetAddressOf(), nullptr) == S_OK)
    {
        // Cameras are listed too
        if (GET_STIDEVICE_TYPE(readNumber(store_ptr.Get(), WIA_DIP_DEV_TYPE, 0)) == StiDeviceTypeScanner)
        {
            job.devices.append({ readText(store_ptr.Get(), WIA_DIP_DEV_ID), readText(store_ptr.Get(), WIA_DIP_DEV_NAME) });
        }
    }
}

/*
 * Finds the glass or the document feeder of a scanner.
 *
 * Parameters:
 * - root_ptr: Scanner.
 * - category: WIA_CATEGORY_FLATBED or WIA_CATEGORY_FEEDER.
 *
 * Returns: Item or null.
 */
static ComPtr<IWiaItem2> findItem(IWiaItem2 *root_ptr, const GUID &category)
{
    ComPtr<IEnumWiaItem2> list_ptr;

    if (FAILED(root_ptr->EnumChildItems(nullptr, &list_ptr)) || list_ptr == nullptr)
    {
        return nullptr;
    }

    ComPtr<IWiaItem2> item_ptr;
    ULONG count = 0;

    while (list_ptr->Next(1, item_ptr.ReleaseAndGetAddressOf(), &count) == S_OK && count == 1)
    {
        GUID found = {};

        if (SUCCEEDED(item_ptr->GetItemCategory(&found)) && found == category)
        {
            return item_ptr;
        }
    }

    return nullptr;
}

/*
 * Scans with the scanner of the job.
 *
 * Parameters:
 * - manager_ptr: Device manager of Windows.
 * - job: Work and result.
 *
 * Returns: Result of Windows.
 */
static HRESULT scan(IWiaDevMgr2 *manager_ptr, ScanJob &job)
{
    ComPtr<IWiaItem2> root_ptr;
    BSTR id_ptr = SysAllocString(reinterpret_cast<const wchar_t *>(job.deviceId.utf16()));
    HRESULT result = manager_ptr->CreateDevice(0, id_ptr, &root_ptr);
    SysFreeString(id_ptr);

    if (FAILED(result) || root_ptr == nullptr)
    {
        return FAILED(result) ? result : WIA_ERROR_OFFLINE;
    }

    ComPtr<IWiaPropertyStorage> device_ptr;
    result = root_ptr.As(&device_ptr);

    if (FAILED(result))
    {
        return result;
    }

    const ComPtr<IWiaItem2> glass_ptr = findItem(root_ptr.Get(), WIA_CATEGORY_FLATBED);
    const ComPtr<IWiaItem2> feeder_ptr = findItem(root_ptr.Get(), WIA_CATEGORY_FEEDER);
    const bool hasPaper = (readNumber(device_ptr.Get(), WIA_DPS_DOCUMENT_HANDLING_STATUS, 0) & FEED_READY) != 0;
    const bool useFeeder = job.source == ScanJob::Feeder
        || (job.source == ScanJob::Automatic && feeder_ptr != nullptr && (hasPaper || glass_ptr == nullptr));
    const ComPtr<IWiaItem2> item_ptr = useFeeder ? feeder_ptr : glass_ptr;

    if (item_ptr == nullptr)
    {
        job.error = useFeeder ? QCoreApplication::translate("Scanner", "This scanner has no document feeder.") : QCoreApplication::translate("Scanner", "This scanner has no glass.");

        return S_OK;
    }

    ComPtr<IWiaPropertyStorage> store_ptr;
    ComPtr<IWiaTransfer> transfer_ptr;
    result = item_ptr.As(&store_ptr);

    if (SUCCEEDED(result))
    {
        result = item_ptr.As(&transfer_ptr);
    }

    if (FAILED(result))
    {
        return result;
    }

    // Every scanner has to offer uncompressed pictures
    PROPSPEC spec = {};
    spec.ulKind = PRSPEC_PROPID;
    spec.propid = WIA_IPA_FORMAT;
    GUID format = WiaImgFmt_BMP;
    PROPVARIANT value;
    PropVariantInit(&value);
    value.vt = VT_CLSID;
    value.puuid = &format;
    result = store_ptr->WriteMultiple(1, &spec, &value, WIA_IPA_FIRST);

    if (FAILED(result))
    {
        return result;
    }

    // A scanner that does not know one of these values keeps its own
    writeNumber(store_ptr.Get(), WIA_IPA_DATATYPE, job.color ? WIA_DATA_COLOR : WIA_DATA_GRAYSCALE);
    writeNumber(store_ptr.Get(), WIA_IPS_XRES, job.dpi);
    writeNumber(store_ptr.Get(), WIA_IPS_YRES, job.dpi);
    const LONG dpi = qMax<LONG>(1, readNumber(store_ptr.Get(), WIA_IPS_XRES, job.dpi));
    const LONG width = static_cast<LONG>(PAPER_WIDTH * dpi);
    const LONG height = static_cast<LONG>(PAPER_HEIGHT * dpi);
    writeNumber(store_ptr.Get(), WIA_IPS_XPOS, 0);
    writeNumber(store_ptr.Get(), WIA_IPS_YPOS, 0);
    writeNumber(store_ptr.Get(), WIA_IPS_XEXTENT, qMin(width, largestNumber(store_ptr.Get(), WIA_IPS_XEXTENT, width)));
    writeNumber(store_ptr.Get(), WIA_IPS_YEXTENT, qMin(height, largestNumber(store_ptr.Get(), WIA_IPS_YEXTENT, height)));

    if (useFeeder)
    {
        writeNumber(store_ptr.Get(), WIA_IPS_PAGES, ALL_PAGES);
    }

#ifdef BREEZE_TEST
    if (job.prepareOnly)
    {
        job.error = QStringLiteral("%1, %2 dpi, %3 x %4 pixels, type %5, glass %6, feeder %7, paper in the feeder %8")
            .arg(useFeeder ? QStringLiteral("feeder") : QStringLiteral("glass")).arg(dpi)
            .arg(readNumber(store_ptr.Get(), WIA_IPS_XEXTENT, -1)).arg(readNumber(store_ptr.Get(), WIA_IPS_YEXTENT, -1))
            .arg(readNumber(store_ptr.Get(), WIA_IPA_DATATYPE, -1)).arg(glass_ptr != nullptr).arg(feeder_ptr != nullptr).arg(hasPaper);

        return S_OK;
    }
#endif

    if (job.cancelled)
    {
        return S_OK;
    }

    ComPtr<PageReceiver> receiver_ptr;
    receiver_ptr.Attach(new PageReceiver(job, static_cast<int>(dpi)));
    result = transfer_ptr->Download(0, receiver_ptr.Get());

    if (SUCCEEDED(result))
    {
        receiver_ptr->finishPage();
    }

    // The feeder reports that it is empty after its last page
    return result == WIA_ERROR_PAPER_EMPTY && !job.pages.isEmpty() ? S_OK : result;
}

void ScannerDevice::run(ScanJob &job)
{
    HRESULT result = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const bool initialized = SUCCEEDED(result);

    {
        ComPtr<IWiaDevMgr2> manager_ptr;
        result = CoCreateInstance(CLSID_WiaDevMgr2, nullptr, CLSCTX_LOCAL_SERVER, IID_PPV_ARGS(&manager_ptr));

        if (SUCCEEDED(result) && job.deviceId.isEmpty())
        {
            listDevices(manager_ptr.Get(), job);
        }
        else if (SUCCEEDED(result))
        {
            result = scan(manager_ptr.Get(), job);
        }
    }

    if (FAILED(result) && !job.cancelled)
    {
        job.error = errorText(result);
    }
    else if (!job.deviceId.isEmpty() && job.pages.isEmpty() && job.error.isEmpty() && !job.cancelled)
    {
        job.error = QCoreApplication::translate("Scanner", "The scanner sent no page.");
    }

    if (initialized)
    {
        CoUninitialize();
    }
}
