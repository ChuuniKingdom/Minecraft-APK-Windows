#include "main_activity.h"
#include "activity_thread.h"
#include "android_stubs.h"
#include "store.h"
#include "xbox_live.h"
#include "lib_http_client.h"
#include "lib_http_client_websocket.h"
#include "cert_manager.h"
#include "package_source.h"
#include "http_stub.h"
#include "fmod.h"
#ifdef HAVE_PULSEAUDIO
#include "pulseaudio.h"
#endif
#ifdef HAVE_SDL3AUDIO
#include "sdl3audio.h"
#endif
#include "java_types.h"
#include "accounts.h"
#ifndef NO_OPENSSL
#include "ecdsa.h"
#endif
#include "webview.h"
#include "jbase64.h"
#include "arrays.h"
#include "locale.h"
#include "playfab.h"
#include "signature.h"
#include "jkeyfactory.h"
#include "uuid.h"
#ifndef NO_OPENSSL
#include "shahasher.h"
#endif
#include "securerandom.h"
#include "android_log.h"
#include "xal_stubs.h"

using namespace FakeJni;

BEGIN_NATIVE_DESCRIPTOR(BuildVersion){Field<&BuildVersion::SDK_INT>{}, "SDK_INT", JFieldID::PUBLIC | JFieldID::STATIC},
    {Field<&BuildVersion::RELEASE>{}, "RELEASE", JFieldID::PUBLIC | JFieldID::STATIC},
    END_NATIVE_DESCRIPTOR

    BEGIN_NATIVE_DESCRIPTOR(PackageInfo){Field<&PackageInfo::versionName>{}, "versionName"},
    END_NATIVE_DESCRIPTOR

    BEGIN_NATIVE_DESCRIPTOR(PackageManager){Function<&PackageManager::getPackageInfo>{}, "getPackageInfo"},
    END_NATIVE_DESCRIPTOR

    BEGIN_NATIVE_DESCRIPTOR(File){Function<&File::getPath>{}, "getPath"},
    END_NATIVE_DESCRIPTOR

    BEGIN_NATIVE_DESCRIPTOR(ClassLoader){Function<&ClassLoader::loadClass>{}, "loadClass"},
    {Function<&ClassLoader::loadClass>{}, "findClass"},
    END_NATIVE_DESCRIPTOR

    BEGIN_NATIVE_DESCRIPTOR(Locale){Function<&Locale::getDefault>{}, "getDefault"},
    {Function<&Locale::toString>{}, "toString"},
    {Function<&Locale::getLanguage>{}, "getLanguage"},
    {Function<&Locale::getCountry>{}, "getCountry"},
    {Function<&Locale::getVariant>{}, "getVariant"},
    {Function<&Locale::getScript>{}, "getScript"},
    END_NATIVE_DESCRIPTOR

    // randomUUID/fromString are STATIC: without the flag the guest's
    // GetStaticMethodID misses them, jnivm hands back a function-less dummy
    // Method, the call resolves to defaultVal() (null jobject), and the guest
    // then calls toString() on that null -> AV (arm 3/5, 2026-12-02).
    BEGIN_NATIVE_DESCRIPTOR(UUID){Function<&UUID::randomUUID>{}, "randomUUID", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&UUID::fromString>{}, "fromString", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&UUID::toString>{}, "toString"},
    END_NATIVE_DESCRIPTOR

    BEGIN_NATIVE_DESCRIPTOR(Context){Function<&Context::getFilesDir>{}, "getFilesDir"},
    {Function<&Context::getCacheDir>{}, "getCacheDir"},
    {Function<&Context::getClassLoader>{}, "getClassLoader"},
    {Function<&Context::getApplicationContext>{}, "getApplicationContext"},
    {Function<&Context::getPackageName>{}, "getPackageName"},
    {Function<&Context::getPackageManager>{}, "getPackageManager"},
    {Function<&Context::startActivity>{}, "startActivity"},
    {Field<&Context::INPUT_METHOD_SERVICE>{}, "INPUT_METHOD_SERVICE", JFieldID::PUBLIC | JFieldID::STATIC},
    END_NATIVE_DESCRIPTOR

    BEGIN_NATIVE_DESCRIPTOR(ContextWrapper){Function<&ContextWrapper::getFilesDir>{}, "getFilesDir"},
    {Function<&ContextWrapper::getCacheDir>{}, "getCacheDir"},
    END_NATIVE_DESCRIPTOR

    // LYRA 2026-12-02: the DEX declares HardwareInformation.getAndroidVersion() as an
    // *instance* method, and the instance entry below already registers it under that
    // exact Java name.  The old static entry registered the same Java name with the
    // STATIC modifier, which is a contract mismatch (the guest's GetMethodID() can
    // never resolve it) and left two entries for one Java method.  Dropped.
    BEGIN_NATIVE_DESCRIPTOR(HardwareInfo){Function<&HardwareInfo::getAndroidVersionInstance>{}, "getAndroidVersion"},
    {Function<&HardwareInfo::getInstallerPackageName>{}, "getInstallerPackageName"},
    {Function<&HardwareInfo::getSoCName>{}, "getSoCName", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&HardwareInfo::getSerialNumber>{}, "getSerialNumber", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&HardwareInfo::getPerformanceCoreCount>{}, "getPerformanceCoreCount", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&HardwareInfo::getNumCores>{}, "getNumCores", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&HardwareInfo::getNumClusters>{}, "getNumClusters", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&HardwareInfo::getDeviceModelName>{}, "getDeviceModelName", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&HardwareInfo::getCPUType>{}, "getCPUType", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&HardwareInfo::getCPUName>{}, "getCPUName", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&HardwareInfo::getCPUFeatures>{}, "getCPUFeatures", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&HardwareInfo::getBoard>{}, "getBoard", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&HardwareInfo::getSignaturesHashCode>{}, "getSignaturesHashCode"},
    {Function<&HardwareInfo::getSecureId>{}, "getSecureId"},
    {Function<&HardwareInfo::getIsRooted>{}, "getIsRooted"},
    END_NATIVE_DESCRIPTOR

    BEGIN_NATIVE_DESCRIPTOR(Activity)
END_NATIVE_DESCRIPTOR

BEGIN_NATIVE_DESCRIPTOR(NativeActivity)
END_NATIVE_DESCRIPTOR

BEGIN_NATIVE_DESCRIPTOR(Application){Function<&Application::getFilesDir>{}, "getFilesDir"},
    {Function<&Application::getCacheDir>{}, "getCacheDir"},
    END_NATIVE_DESCRIPTOR

BEGIN_NATIVE_DESCRIPTOR(ActivityThread){Function<&ActivityThread::currentActivityThread>{}, "currentActivityThread", FakeJni::JMethodID::Modifiers::STATIC},
    {Function<&ActivityThread::currentApplication>{}, "currentApplication", FakeJni::JMethodID::Modifiers::STATIC},
    {Function<&ActivityThread::getApplication>{}, "getApplication"},
    {Function<&ActivityThread::getSystemContext>{}, "getSystemContext"},
    END_NATIVE_DESCRIPTOR

BEGIN_NATIVE_DESCRIPTOR(NetworkMonitor)
END_NATIVE_DESCRIPTOR

BEGIN_NATIVE_DESCRIPTOR(MainActivity){Constructor<MainActivity>{}},
    // LYRA 2026-12-02: the guest reads this instance field ("Unresolved
    // symbol, Class=`com/mojang/minecraftpe/MainActivity`,
    // Field=`mBrazeManager`").  It is public in the DEX.
    {Field<&MainActivity::mBrazeManager>{}, "mBrazeManager", JFieldID::PUBLIC},
    {Function<&MainActivity::getAndroidVersion>{}, "getAndroidVersion"},
    {Function<&MainActivity::getScreenHeight>{}, "getScreenHeight"},
    {Function<&MainActivity::getScreenWidth>{}, "getScreenWidth"},
    {Function<&MainActivity::getDisplayHeight>{}, "getDisplayHeight"},
    {Function<&MainActivity::getDisplayWidth>{}, "getDisplayWidth"},
    {Function<&MainActivity::isNetworkEnabled>{}, "isNetworkEnabled"},
    {Function<&MainActivity::isChromebook>{}, "isChromebook"},
    {Function<&MainActivity::getLocale>{}, "getLocale"},
    {Function<&MainActivity::getDeviceModel>{}, "getDeviceModel"},
    {Function<&MainActivity::getExternalStoragePath>{}, "getExternalStoragePath"},
    {Function<&MainActivity::getInternalStoragePath>{}, "getInternalStoragePath"},
    {Function<&MainActivity::getLegacyExternalStoragePath>{}, "getLegacyExternalStoragePath"},
    {Function<&MainActivity::hasWriteExternalStoragePermission>{}, "hasWriteExternalStoragePermission"},
    {Function<&MainActivity::hasReadMediaImagesPermission>{}, "hasReadMediaImagesPermission"},
    {Function<&MainActivity::getHardwareInfo>{}, "getHardwareInfo"},
    {Function<&MainActivity::createUUID>{}, "createUUID"},
    {Function<&MainActivity::getFileDataBytes>{}, "getFileDataBytes"},
    {Function<&MainActivity::getIPAddresses>{}, "getIPAddresses"},
    {Function<&MainActivity::getBroadcastAddresses>{}, "getBroadcastAddresses"},
    {Function<&MainActivity::showKeyboard>{}, "showKeyboard"},
    {Function<&MainActivity::hideKeyboard>{}, "hideKeyboard"},
    {Function<&MainActivity::updateTextboxText>{}, "updateTextboxText"},
    {Function<&MainActivity::setTextBoxBackend>{}, "setTextBoxBackend"},
    {Function<&MainActivity::getTextBoxBackend>{}, "getTextBoxBackend"},
    {Function<&MainActivity::getCursorPosition>{}, "getCursorPosition"},
    {Function<&MainActivity::getCaretPosition>{}, "getCaretPosition"},
    {Function<&MainActivity::setCaretPosition>{}, "setCaretPosition"},
    {Function<&MainActivity::getUsedMemory>{}, "getUsedMemory"},
    {Function<&MainActivity::getFreeMemory>{}, "getFreeMemory"},
    {Function<&MainActivity::getTotalMemory>{}, "getTotalMemory"},
    {Function<&MainActivity::getMemoryLimit>{}, "getMemoryLimit"},
    {Function<&MainActivity::getAvailableMemory>{}, "getAvailableMemory"},
    {Function<&MainActivity::pickImage>{}, "pickImage"},
    {Function<&MainActivity::initializeXboxLive>{}, "initializeXboxLive"},
    {Function<&MainActivity::initializeXboxLive2>{}, "initializeXboxLive"},
    {Function<&MainActivity::initializeLibHttpClient>{}, "initializeLibHttpClient"},
    // {Function<&MainActivity::getSecureStorageKey> {}, "getSecureStorageKey"},
    {Function<&MainActivity::lockCursor>{}, "lockCursor"},
    {Function<&MainActivity::unlockCursor>{}, "unlockCursor"},
    {Function<&MainActivity::getImageData>{}, "getImageData"},
    {Function<&MainActivity::tick>{}, "tick"},
    {Function<&MainActivity::getPixelsPerMillimeter>{}, "getPixelsPerMillimeter"},
    {Function<&MainActivity::getPlatformDpi>{}, "getPlatformDpi"},
    {Function<&MainActivity::startPlayIntegrityCheck>{}, "startPlayIntegrityCheck"},
    {Function<&MainActivity::requestIntegrityToken>{}, "requestIntegrityToken"},
    {Function<&MainActivity::launchUri>{}, "launchUri"},
    {Function<&MainActivity::share>{}, "share"},
    {Function<&MainActivity::shareFile>{}, "shareFile"},
    {Function<&MainActivity::openFile>{}, "openFile"},
    {Function<&MainActivity::saveFile>{}, "saveFile"},
    {Function<&MainActivity::setClipboard>{}, "setClipboard"},
    {Function<&MainActivity::hasHardwareKeyboard>{}, "hasHardwareKeyboard"},
    {Function<&MainActivity::runNativeCallbackOnUiThread>{}, "runNativeCallbackOnUiThread"},
    {Function<&MainActivity::getKeyFromKeyCode>{}, "getKeyFromKeyCode"},
    {Function<&MainActivity::supportsSizeQuery>{}, "supportsSizeQuery"},
    {Function<&MainActivity::getAllocatableBytes>{}, "getAllocatableBytes"},
    {Function<&MainActivity::calculateAvailableDiskFreeSpace>{}, "calculateAvailableDiskFreeSpace"},
    {Function<&MainActivity::getUsableSpace>{}, "getUsableSpace"},
    {Function<&MainActivity::checkLicense>{}, "checkLicense"},
    {Function<&MainActivity::vibrate>{}, "vibrate"},
    {Function<&MainActivity::setVolume>{}, "setVolume"},
    {Function<&MainActivity::quit>{}, "quit"},
    {Function<&MainActivity::setKeepScreenOnFlag>{}, "setKeepScreenOnFlag"},
    {Function<&MainActivity::setIsPowerVR>{}, "setIsPowerVR"},
    {Function<&MainActivity::setMulticastReferenceCounting>{}, "setMulticastReferenceCounting"},
    {Function<&MainActivity::acquireMulticast>{}, "acquireMulticast"},
    {Function<&MainActivity::releaseMulticast>{}, "releaseMulticast"},
    {Function<&MainActivity::initializeMulticast>{}, "initializeMulticast"},
    {Function<&MainActivity::isMulticastHeld>{}, "isMulticastHeld"},
    {Function<&MainActivity::setFileDialogCallback>{}, "setFileDialogCallback"},
    {Function<&MainActivity::setSecureStorageKey>{}, "setSecureStorageKey"},
    {Function<&MainActivity::getSecureStorageKey>{}, "getSecureStorageKey"},
    {Function<&MainActivity::requestStoragePermission>{}, "requestStoragePermission"},
    {Function<&MainActivity::initiateUserInput>{}, "initiateUserInput"},
    {Function<&MainActivity::openAndroidAppSettings>{}, "openAndroidAppSettings"},
    {Function<&MainActivity::buyGame>{}, "buyGame"},
    {Function<&MainActivity::displayDialog>{}, "displayDialog"},
    {Function<&MainActivity::deviceIdCorrelationStart>{}, "deviceIdCorrelationStart"},
    {Function<&MainActivity::copyToPickedFile>{}, "copyToPickedFile"},
    // ARGENT-69 2026-12-04: the guest asks for the file it picked with this
    // one.  Without it the guest's lookup failed and the skin import ended
    // in "Please import a .png file of dimensions 64x64, 64x32, or 128x128".
    {Function<&MainActivity::copyFromPickedFile>{}, "copyFromPickedFile"},
    {Function<&MainActivity::updateLocalization>{}, "updateLocalization"},
    {Function<&MainActivity::supportsTTSLanguage>{}, "supportsTTSLanguage"},
    {Function<&MainActivity::startTextToSpeech>{}, "startTextToSpeech"},
    {Function<&MainActivity::stopTextToSpeech>{}, "stopTextToSpeech"},
    {Function<&MainActivity::setTTSLanguage>{}, "setTTSLanguage"},
    {Function<&MainActivity::isTextToSpeechInProgress>{}, "isTextToSpeechInProgress"},
    {Function<&MainActivity::isTTSInstalled>{}, "isTTSInstalled"},
    {Function<&MainActivity::isTTSEnabled>{}, "isTTSEnabled"},
    {Function<&MainActivity::setCachedDeviceId>{}, "setCachedDeviceId"},
    {Function<&MainActivity::saveScreenshot>{}, "saveScreenshot", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&MainActivity::postScreenshotToFacebook>{}, "postScreenshotToFacebook", JMethodID::PUBLIC},
    {Function<&MainActivity::getAccessToken>{}, "getAccessToken"},
    {Function<&MainActivity::getProfileName>{}, "getProfileName"},
    {Function<&MainActivity::getProfileId>{}, "getProfileId"},
    {Function<&MainActivity::getClientId>{}, "getClientId"},
    {Function<&MainActivity::getLegacyDeviceID>{}, "getLegacyDeviceID"},
    {Function<&MainActivity::getClipboardText>{}, "getClipboardText"},
    {Function<&MainActivity::getPlatformStringVar>{}, "getPlatformStringVar"},
    {Function<&MainActivity::getAPIVersion>{}, "getAPIVersion"},
    {Function<&MainActivity::getSystemService>{}, "getSystemService"},
    {Function<&MainActivity::getWindow>{}, "getWindow"},
    {Function<&MainActivity::getUserInputString>{}, "getUserInputString"},
    {Function<&MainActivity::getUserInputStatus>{}, "getUserInputStatus"},
    {Function<&MainActivity::getTotalSpace>{}, "getTotalSpace"},
    {Function<&MainActivity::getDebugMemoryInfo>{}, "getDebugMemoryInfo"},
    {Function<&MainActivity::getTimeFromProcessStart>{}, "getTimeFromProcessStart"},
    {Function<&MainActivity::getLowMemoryThreshold>{}, "getLowMemoryThreshold"},
    {Function<&MainActivity::getKeyboardHeight>{}, "getKeyboardHeight"},
    {Function<&MainActivity::getIsRunningInBrowserStack>{}, "getIsRunningInBrowserStack"},
    {Function<&MainActivity::isTablet>{}, "isTablet"},
    {Function<&MainActivity::hasBuyButtonWhenInvalidLicense>{}, "hasBuyButtonWhenInvalidLicense"},
    {Function<&MainActivity::initializeCrashManager>{}, "initializeCrashManager"},
    {Function<&MainActivity::initializeAppExitInfoHelper>{}, "initializeAppExitInfoHelper"},
    {Function<&MainActivity::getThermalMonitor>{}, "getThermalMonitor"},
    {Function<&MainActivity::getBatteryMonitor>{}, "getBatteryMonitor"},
    END_NATIVE_DESCRIPTOR

    BEGIN_NATIVE_DESCRIPTOR(TextInputState)
    {FakeJni::Constructor<TextInputState, std::shared_ptr<FakeJni::JString>, FakeJni::JInt, FakeJni::JInt, FakeJni::JInt, FakeJni::JInt>{}},
    {FakeJni::Field<&TextInputState::text>{}, "text", FakeJni::JFieldID::PUBLIC },
    {FakeJni::Field<&TextInputState::selectionStart>{}, "selectionStart", FakeJni::JFieldID::PUBLIC },
    {FakeJni::Field<&TextInputState::selectionEnd>{}, "selectionEnd", FakeJni::JFieldID::PUBLIC },
    {FakeJni::Field<&TextInputState::composingRegionStart>{}, "composingRegionStart", FakeJni::JFieldID::PUBLIC },
    {FakeJni::Field<&TextInputState::composingRegionEnd>{}, "composingRegionEnd", FakeJni::JFieldID::PUBLIC },
    END_NATIVE_DESCRIPTOR
    BEGIN_NATIVE_DESCRIPTOR(TextInputConnection)
    {FakeJni::Constructor<TextInputConnection>{}},
    {FakeJni::Function<&TextInputConnection::setState>{}, "setState", FakeJni::JMethodID::PUBLIC },
    {FakeJni::Function<&TextInputConnection::setSoftKeyboardActive>{}, "setSoftKeyboardActive", FakeJni::JMethodID::PUBLIC },
    {FakeJni::Function<&TextInputConnection::restartInput>{}, "restartInput", FakeJni::JMethodID::PUBLIC },
    END_NATIVE_DESCRIPTOR

    BEGIN_NATIVE_DESCRIPTOR(JGameActivity)
    {FakeJni::Function<&JGameActivity::finish>{}, "finish", FakeJni::JMethodID::PUBLIC },
    {FakeJni::Function<&JGameActivity::setWindowFlags>{}, "setWindowFlags", FakeJni::JMethodID::PUBLIC },
    {FakeJni::Function<&JGameActivity::setImeEditorInfoFields>{}, "setImeEditorInfoFields", FakeJni::JMethodID::PUBLIC },
    {FakeJni::Function<&JGameActivity::getWindowInsets>{}, "getWindowInsets", FakeJni::JMethodID::PUBLIC },
    {FakeJni::Function<&JGameActivity::getWaterfallInsets>{}, "getWaterfallInsets", FakeJni::JMethodID::PUBLIC },
    END_NATIVE_DESCRIPTOR
    
    BEGIN_NATIVE_DESCRIPTOR(CharBuffer)
    {FakeJni::Function<&CharBuffer::toString>{}, "toString", FakeJni::JMethodID::PUBLIC },
    END_NATIVE_DESCRIPTOR
    BEGIN_NATIVE_DESCRIPTOR(Charset)
    {FakeJni::Function<&Charset::forName>{}, "forName", FakeJni::JMethodID::PUBLIC | FakeJni::JMethodID::STATIC },
    {FakeJni::Function<&Charset::decode>{}, "decode", FakeJni::JMethodID::PUBLIC },
    END_NATIVE_DESCRIPTOR


    BEGIN_NATIVE_DESCRIPTOR(AccountManager){Function<&AccountManager::get>{}, "get"},
    {Function<&AccountManager::getAccountsByType>{}, "getAccountsByType"},
    END_NATIVE_DESCRIPTOR

    BEGIN_NATIVE_DESCRIPTOR(Account)
END_NATIVE_DESCRIPTOR

BEGIN_NATIVE_DESCRIPTOR(JellyBeanDeviceManager)
END_NATIVE_DESCRIPTOR

BEGIN_NATIVE_DESCRIPTOR(PlayIntegrity)
END_NATIVE_DESCRIPTOR

BEGIN_NATIVE_DESCRIPTOR(StoreListener)
END_NATIVE_DESCRIPTOR

BEGIN_NATIVE_DESCRIPTOR(NativeStoreListener){NativeStoreListenerCtor{}}, // ARGENT atfix11: records lastCreated
    {FakeJni::Function<&NativeStoreListener::onStoreInitialized>{}, "onStoreInitialized", FakeJni::JMethodID::PUBLIC},
    {FakeJni::Function<&NativeStoreListener::onPurchaseCanceled>{}, "onPurchaseCanceled", FakeJni::JMethodID::PUBLIC},
    {FakeJni::Function<&NativeStoreListener::onPurchaseFailed>{}, "onPurchaseFailed", FakeJni::JMethodID::PUBLIC},
    {FakeJni::Function<&NativeStoreListener::onPurchasePending>{}, "onPurchasePending", FakeJni::JMethodID::PUBLIC},
    {FakeJni::Function<&NativeStoreListener::onPurchasePlatformStoreFailed>{}, "onPurchasePlatformStoreFailed", FakeJni::JMethodID::PUBLIC},
    {FakeJni::Function<&NativeStoreListener::onPurchaseSuccessful>{}, "onPurchaseSuccessful", FakeJni::JMethodID::PUBLIC},
    {FakeJni::Function<&NativeStoreListener::onQueryProductsFail>{}, "onQueryProductsFail", FakeJni::JMethodID::PUBLIC},
    {FakeJni::Function<&NativeStoreListener::onQueryProductsSuccess>{}, "onQueryProductsSuccess", FakeJni::JMethodID::PUBLIC},
    {FakeJni::Function<&NativeStoreListener::onQueryPurchasesFail>{}, "onQueryPurchasesFail", FakeJni::JMethodID::PUBLIC},
    {FakeJni::Function<&NativeStoreListener::onQueryPurchasesSuccess>{}, "onQueryPurchasesSuccess", FakeJni::JMethodID::PUBLIC},
    END_NATIVE_DESCRIPTOR

    BEGIN_NATIVE_DESCRIPTOR(Purchase){FakeJni::Field<&Purchase::mProductId>{}, "mProductId", FakeJni::JFieldID::PUBLIC},
    {FakeJni::Field<&Purchase::mReceipt>{}, "mReceipt", FakeJni::JFieldID::PUBLIC},
    {FakeJni::Field<&Purchase::mPurchaseActive>{}, "mPurchaseActive", FakeJni::JFieldID::PUBLIC},
    {FakeJni::Field<&Purchase::mPlatformPurchaseId>{}, "mPlatformPurchaseId", FakeJni::JFieldID::PUBLIC},
    END_NATIVE_DESCRIPTOR

    BEGIN_NATIVE_DESCRIPTOR(Product){FakeJni::Field<&Product::mId>{}, "mId", FakeJni::JFieldID::PUBLIC},
    {FakeJni::Field<&Product::mPrice>{}, "mPrice", FakeJni::JFieldID::PUBLIC},
    {FakeJni::Field<&Product::mCurrencyCode>{}, "mCurrencyCode", FakeJni::JFieldID::PUBLIC},
    {FakeJni::Field<&Product::mUnformattedPrice>{}, "mUnformattedPrice", FakeJni::JFieldID::PUBLIC},
    END_NATIVE_DESCRIPTOR

    BEGIN_NATIVE_DESCRIPTOR(NotificationListenerService){FakeJni::Function<&NotificationListenerService::getDeviceRegistrationToken>{}, "getDeviceRegistrationToken", FakeJni::JMethodID::PUBLIC | FakeJni::JMethodID::STATIC},
    END_NATIVE_DESCRIPTOR

    BEGIN_NATIVE_DESCRIPTOR(Store){FakeJni::Function<&Store::receivedLicenseResponse>{}, "receivedLicenseResponse", FakeJni::JMethodID::PUBLIC},
    {FakeJni::Function<&Store::hasVerifiedLicense>{}, "hasVerifiedLicense", FakeJni::JMethodID::PUBLIC},
    {FakeJni::Function<&Store::getStoreId>{}, "getStoreId", FakeJni::JMethodID::PUBLIC},
    {FakeJni::Function<&Store::getProductSkuPrefix>{}, "getProductSkuPrefix", FakeJni::JMethodID::PUBLIC},
    {FakeJni::Function<&Store::getRealmsSkuPrefix>{}, "getRealmsSkuPrefix", FakeJni::JMethodID::PUBLIC},
    {FakeJni::Function<&Store::getExtraLicenseData>{}, "getExtraLicenseData", FakeJni::JMethodID::PUBLIC},
    {FakeJni::Function<&Store::queryProducts>{}, "queryProducts", FakeJni::JMethodID::PUBLIC},
    {FakeJni::Function<&Store::purchase>{}, "purchase", FakeJni::JMethodID::PUBLIC},
    {FakeJni::Function<&Store::purchaseGame>{}, "purchaseGame", FakeJni::JMethodID::PUBLIC},
    {FakeJni::Function<&Store::acknowledgePurchase>{}, "acknowledgePurchase", FakeJni::JMethodID::PUBLIC},
    {FakeJni::Function<&Store::queryPurchases>{}, "queryPurchases", FakeJni::JMethodID::PUBLIC},
    {FakeJni::Function<&Store::destructor>{}, "destructor", FakeJni::JMethodID::PUBLIC},
    END_NATIVE_DESCRIPTOR

    BEGIN_NATIVE_DESCRIPTOR(ExtraLicenseResponseData){FakeJni::Function<&ExtraLicenseResponseData::getValidationTime>{}, "getValidationTime", FakeJni::JMethodID::PUBLIC},
    {FakeJni::Function<&ExtraLicenseResponseData::getRetryUntilTime>{}, "getRetryUntilTime", FakeJni::JMethodID::PUBLIC},
    {FakeJni::Function<&ExtraLicenseResponseData::getRetryAttempts>{}, "getRetryAttempts", FakeJni::JMethodID::PUBLIC},
    END_NATIVE_DESCRIPTOR

    BEGIN_NATIVE_DESCRIPTOR(StoreFactory){Constructor<StoreFactory>{}},
    {Function<&StoreFactory::createGooglePlayStore>{}, "createGooglePlayStore", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&StoreFactory::createAmazonAppStore>{}, "createAmazonAppStore", JMethodID::PUBLIC | JMethodID::STATIC},
    END_NATIVE_DESCRIPTOR

// T81bd 2026-11-29: XboxInterop/XboxLocalStorage definitions live in xbox_live.cpp,
// which is excluded under MCPELAUNCHER_NO_XBOXLIVE - guard the descriptors too.
#ifndef MCPELAUNCHER_NO_XBOXLIVE
    // 2026-12-02 arm 7-10 実測 (ARGENT, run-argent-signin-xal-chain.md):
    // the five init-time methods below MUST stay flagless (dummy resolution).
    // With STATIC set, the guest's static lookup resolves the real function and
    // the guest throws an uncaught Xal::Exception right after GetLocale returns
    // (arm 7/8/9 abort at t=1s); flagless, the dummy path is tolerated and the
    // run is clean (arm 10: 90s, sign-in dialog reached). InvokeMSA /
    // InvokeAuthFlow stay STATIC: they only fire on the sign-in click and are
    // the real MSA ticket path.
    BEGIN_NATIVE_DESCRIPTOR(XboxInterop){Function<&XboxInterop::getLocalStoragePath>{}, "GetLocalStoragePath"},
    {Function<&XboxInterop::readConfigFile>{}, "ReadConfigFile"},
    {Function<&XboxInterop::getLocale>{}, "getLocale"},
    {Function<&XboxInterop::invokeMSA>{}, "InvokeMSA", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&XboxInterop::invokeAuthFlow>{}, "InvokeAuthFlow", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&XboxInterop::initCLL>{}, "InitCLL"},
    {Function<&XboxInterop::logCLL>{}, "LogCLL"},
    END_NATIVE_DESCRIPTOR

    BEGIN_NATIVE_DESCRIPTOR(XboxLocalStorage){Function<&XboxLocalStorage::getPath>{}, "getPath", JMethodID::PUBLIC | JMethodID::STATIC},
    END_NATIVE_DESCRIPTOR
#endif

#ifndef NO_OPENSSL
    BEGIN_NATIVE_DESCRIPTOR(Ecdsa){Constructor<Ecdsa>{}},
    {Function<&Ecdsa::sign>{}, "sign"},
    {Function<&Ecdsa::getPublicKey>{}, "getPublicKey"},
    {Function<&Ecdsa::generateKey>{}, "generateKey"},
    {Function<&Ecdsa::restoreKeyAndId>{}, "restoreKeyAndId", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&Ecdsa::getUniqueId>{}, "getUniqueId"},
    // ARGENT 2026-12-03 (arm 13 JNIVM trace): the guest calls this right
    // after generateKey() during XAL init:
    //   "Unresolved symbol, Class=`com/microsoft/xal/crypto/Ecdsa`,
    //    Method=`storeKeyPairAndId`, Signature=`(Landroid/content/Context;Ljava/lang/String;)Z`"
    // It is an *instance* method, so a flagless entry is enough (jnivm's
    // GetMethodID does not require the STATIC bit - only GetStaticMethodID
    // does).  Without it the device key never reached the disk and the XAL
    // had no persisted key id for the RST it signs the sisu request with.
    {Function<&Ecdsa::storeKeyPairAndId>{}, "storeKeyPairAndId"},
    END_NATIVE_DESCRIPTOR

    BEGIN_NATIVE_DESCRIPTOR(EcdsaPublicKey){Function<&EcdsaPublicKey::getBase64UrlX>{}, "getBase64UrlX"},
    {Function<&EcdsaPublicKey::getBase64UrlY>{}, "getBase64UrlY"},
    END_NATIVE_DESCRIPTOR
#endif

    BEGIN_NATIVE_DESCRIPTOR(HttpClientRequest){Constructor<HttpClientRequest>{}},
    // "<init>(Landroid/content/Context;)V" - required by the guest's libHttpClient.Android.so
    {Constructor<HttpClientRequest, std::shared_ptr<Context>>{}},
    {Function<&HttpClientRequest::isNetworkAvailable>{}, "isNetworkAvailable"},
    {Function<&HttpClientRequest::createClientRequest>{}, "createClientRequest"},
    {Function<&HttpClientRequest::setHttpUrl>{}, "setHttpUrl"},
    {Function<&HttpClientRequest::setHttpMethodAndBody>{}, "setHttpMethodAndBody"},
    {Function<&HttpClientRequest::setHttpMethodAndBody2>{}, "setHttpMethodAndBody"},
    {Function<&HttpClientRequest::setHttpHeader>{}, "setHttpHeader"},
    {Function<&HttpClientRequest::doRequestAsync>{}, "doRequestAsync"},
    END_NATIVE_DESCRIPTOR

    BEGIN_NATIVE_DESCRIPTOR(HttpClientWebSocket){Constructor<HttpClientWebSocket, JLong>{}},
    {FakeJni::Field<&HttpClientWebSocket::owner>{}, "owner", FakeJni::JFieldID::PUBLIC},
    // LYRA 2026-12-02: the guest sets and reads the websocket keep-alive
    // interval ("Unresolved symbol, Class=`com/xbox/httpclient/
    // HttpClientWebSocket`, Method=`setPingInterval`").
    {FakeJni::Field<&HttpClientWebSocket::pingInterval>{}, "pingInterval", FakeJni::JFieldID::PUBLIC},

    {Function<&HttpClientWebSocket::connect>{}, "connect"},
    {Function<&HttpClientWebSocket::addHeader>{}, "addHeader"},
    {Function<&HttpClientWebSocket::sendMessage>{}, "sendMessage"},
    {Function<&HttpClientWebSocket::sendBinaryMessage>{}, "sendBinaryMessage"},
    {Function<&HttpClientWebSocket::disconnect>{}, "disconnect"},
    {Function<&HttpClientWebSocket::setPingInterval>{}, "setPingInterval"},
    END_NATIVE_DESCRIPTOR

    BEGIN_NATIVE_DESCRIPTOR(HttpClientResponse){Function<&HttpClientResponse::getNumHeaders>{}, "getNumHeaders"},
    {Function<&HttpClientResponse::getHeaderNameAtIndex>{}, "getHeaderNameAtIndex"},
    {Function<&HttpClientResponse::getHeaderValueAtIndex>{}, "getHeaderValueAtIndex"},
    {Function<&HttpClientResponse::getResponseBodyBytes>{}, "getResponseBodyBytes"},
    {Function<&HttpClientResponse::getResponseBodyBytes2>{}, "getResponseBodyBytes"},
    {Function<&HttpClientResponse::getResponseCode>{}, "getResponseCode"},
    END_NATIVE_DESCRIPTOR

    BEGIN_NATIVE_DESCRIPTOR(NativeOutputStream)
END_NATIVE_DESCRIPTOR
BEGIN_NATIVE_DESCRIPTOR(NativeInputStream)
END_NATIVE_DESCRIPTOR
BEGIN_NATIVE_DESCRIPTOR(NetworkObserver)
    {Function<&NetworkObserver::Initialize>{}, "Initialize", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&NetworkObserver::Cleanup>{}, "Cleanup", JMethodID::PUBLIC | JMethodID::STATIC},
END_NATIVE_DESCRIPTOR

// android/util/Log - the guest's native code logs through it.  Without the
// fake every Log.d/e lookup resolves to a silent no-op stub and the guest's
// own diagnostics are lost.
BEGIN_NATIVE_DESCRIPTOR(AndroidLog){Function<&AndroidLog::v>{}, "v", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&AndroidLog::d>{}, "d", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&AndroidLog::i>{}, "i", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&AndroidLog::w>{}, "w", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&AndroidLog::e>{}, "e", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&AndroidLog::w2>{}, "w", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&AndroidLog::e2>{}, "e", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&AndroidLog::wtf>{}, "wtf", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&AndroidLog::println>{}, "println", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&AndroidLog::isLoggable>{}, "isLoggable", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&AndroidLog::getStackTraceString>{}, "getStackTraceString", JMethodID::PUBLIC | JMethodID::STATIC},
    END_NATIVE_DESCRIPTOR

#ifndef MCPELAUNCHER_NO_XBOXLIVE
BEGIN_NATIVE_DESCRIPTOR(XboxLoginCallback){Function<&XboxLoginCallback::onLogin>{}, "onLogin"},
    {Function<&XboxLoginCallback::onSuccess>{}, "onSuccess"},
    {Function<&XboxLoginCallback::onError>{}, "onError"},
    END_NATIVE_DESCRIPTOR
#endif

    BEGIN_NATIVE_DESCRIPTOR(InputStream)
END_NATIVE_DESCRIPTOR

BEGIN_NATIVE_DESCRIPTOR(ByteArrayInputStream){Constructor<ByteArrayInputStream, std::shared_ptr<FakeJni::JByteArray>>{}},
    END_NATIVE_DESCRIPTOR

    BEGIN_NATIVE_DESCRIPTOR(Certificate)
END_NATIVE_DESCRIPTOR

BEGIN_NATIVE_DESCRIPTOR(X509Certificate)
END_NATIVE_DESCRIPTOR

BEGIN_NATIVE_DESCRIPTOR(CertificateFactory){Function<&CertificateFactory::getInstance>{}, "getInstance"},
    {Function<&CertificateFactory::generateCertificate>{}, "generateCertificate"},
    END_NATIVE_DESCRIPTOR

    BEGIN_NATIVE_DESCRIPTOR(TrustManager)
END_NATIVE_DESCRIPTOR

BEGIN_NATIVE_DESCRIPTOR(X509TrustManager)
END_NATIVE_DESCRIPTOR

BEGIN_NATIVE_DESCRIPTOR(TrustManagerFactory){Function<&TrustManagerFactory::getInstance>{}, "getInstance"},
    {Function<&TrustManagerFactory::getTrustManagers>{}, "getTrustManagers"},
    END_NATIVE_DESCRIPTOR

    BEGIN_NATIVE_DESCRIPTOR(StrictHostnameVerifier){Constructor<StrictHostnameVerifier>{}},
    END_NATIVE_DESCRIPTOR

    BEGIN_NATIVE_DESCRIPTOR(PackageSource)
END_NATIVE_DESCRIPTOR

BEGIN_NATIVE_DESCRIPTOR(PackageSourceListener)
END_NATIVE_DESCRIPTOR

BEGIN_NATIVE_DESCRIPTOR(NativePackageSourceListener){Constructor<NativePackageSourceListener>{}},
    END_NATIVE_DESCRIPTOR

    BEGIN_NATIVE_DESCRIPTOR(PackageSourceFactory){Function<&PackageSourceFactory::createGooglePlayPackageSource>{}, "createGooglePlayPackageSource"},
    END_NATIVE_DESCRIPTOR

    BEGIN_NATIVE_DESCRIPTOR(Header)
END_NATIVE_DESCRIPTOR

BEGIN_NATIVE_DESCRIPTOR(HTTPResponse){Function<&HTTPResponse::getStatus>{}, "getStatus"},
    {Function<&HTTPResponse::getBody>{}, "getBody"},
    {Function<&HTTPResponse::getResponseCode>{}, "getResponseCode"},
    {Function<&HTTPResponse::getHeaders>{}, "getHeaders"},
    END_NATIVE_DESCRIPTOR

    BEGIN_NATIVE_DESCRIPTOR(HTTPRequest){Function<&HTTPRequest::setURL>{}, "setURL"},
    {Function<&HTTPRequest::setRequestBody>{}, "setRequestBody"},
    {Function<&HTTPRequest::setCookieData>{}, "setCookieData"},
    {Function<&HTTPRequest::setContentType>{}, "setContentType"},
    {Function<&HTTPRequest::send>{}, "send"},
    {Function<&HTTPRequest::abort>{}, "abort"},
    {Constructor<HTTPRequest>{}},
    END_NATIVE_DESCRIPTOR

#if defined(HAVE_PULSEAUDIO) || defined(HAVE_SDL3AUDIO)
    BEGIN_NATIVE_DESCRIPTOR(AudioDevice){Constructor<AudioDevice>{}},
    {Function<&AudioDevice::init>{}, "init"},
    {Function<&AudioDevice::write>{}, "write"},
    {Function<&AudioDevice::write2>{}, "write"},
    {Function<&AudioDevice::close>{}, "close"},
    END_NATIVE_DESCRIPTOR
#endif

#ifndef NO_OPENSSL
    BEGIN_NATIVE_DESCRIPTOR(ShaHasher){Constructor<ShaHasher>{}},
    {Function<&ShaHasher::AddBytes>{}, "AddBytes"},
    {Function<&ShaHasher::SignHash>{}, "SignHash"},
    END_NATIVE_DESCRIPTOR
#endif

    BEGIN_NATIVE_DESCRIPTOR(SecureRandom){Function<&SecureRandom::GenerateRandomBytes>{}, "GenerateRandomBytes", JMethodID::PUBLIC | JMethodID::STATIC},
    END_NATIVE_DESCRIPTOR

    // 2026-12-02 (ARGENT, run-argent-signin-xal-chain.md arms 6-10): guest calls
    // WebView::showUrl as a STATIC method with sig
    // (JLandroid/content/Context;Ljava/lang/String;Ljava/lang/String;I[Ljava/lang/String;[Ljava/lang/String;Z)V.
    // Without the STATIC flag the lookup misses and jnivm returns a function-less
    // dummy void, so XAL believes it opened the TCUI web view and then waits
    // forever for the urlOperation callback (silent stall). STATIC makes the real
    // host web view (CLI / Win32 per XAL_WEBVIEW_USE_*) launch on sign-in.
    BEGIN_NATIVE_DESCRIPTOR(WebView){Function<&WebView::showUrl>{}, "showUrl", JMethodID::PUBLIC | JMethodID::STATIC},
    END_NATIVE_DESCRIPTOR

    BEGIN_NATIVE_DESCRIPTOR(BrowserLaunchActivity){Function<&BrowserLaunchActivity::showUrl>{}, "showUrl", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&BrowserLaunchActivity::showUrl2>{}, "showUrl", JMethodID::PUBLIC | JMethodID::STATIC},
    END_NATIVE_DESCRIPTOR

    // XAL Java surface - see xal_stubs.h. The two host stubs need STATIC flags
    // (guest calls them via GetStaticMethodID); the guest-native shells stay
    // empty (RegisterNatives binds their methods from the guest).
    BEGIN_NATIVE_DESCRIPTOR(XalInitTelemetry){Function<&XalInitTelemetry::initOneDS>{}, "initOneDS", JMethodID::PUBLIC | JMethodID::STATIC},
    END_NATIVE_DESCRIPTOR

    BEGIN_NATIVE_DESCRIPTOR(XalDeviceInfo){Function<&XalDeviceInfo::GetOsVersion>{}, "GetOsVersion", JMethodID::PUBLIC | JMethodID::STATIC},
    END_NATIVE_DESCRIPTOR

    // ARGENT 2026-12-03 (arm 13 JNIVM trace): the guest calls
    //   "Unresolved symbol, Class=`com/microsoft/xal/androidjava/PresenceManager`,
    //    StaticMethod=`attach`, Signature=`()V`"
    // while its XAL stack comes up.  The guest exports only
    // pausePresence/resumePresence, so `attach` has to be answered by the
    // host.  GetStaticMethodID requires the STATIC bit on the descriptor
    // entry, otherwise jnivm builds an "Unresolved symbol" dummy.
    BEGIN_NATIVE_DESCRIPTOR(XalPresenceManager){Function<&XalPresenceManager::attach>{}, "attach", JMethodID::PUBLIC | JMethodID::STATIC},
    END_NATIVE_DESCRIPTOR

    // 2026-12-03 (ARGENT, sign-in chain arm 11): XalLogger/LogEntry/LogLevel are
    // implemented host-side (xal_stubs.h) so the guest XAL native's log calls
    // print as [XAL] in the port log. Port descriptors are probed before the
    // guest's RegisterNatives (AllowNative=false, commit 204813a), so
    // nativeLogBatch binds to this implementation, not the guest export.
    BEGIN_NATIVE_DESCRIPTOR(XalLoggerLogLevel){Constructor<XalLoggerLogLevel, std::shared_ptr<FakeJni::JString>, FakeJni::JInt, FakeJni::JInt, FakeJni::JChar>{}},
    {Function<&XalLoggerLogLevel::valueOf>{}, "valueOf", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&XalLoggerLogLevel::values>{}, "values", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&XalLoggerLogLevel::ToChar>{}, "ToChar"},
    {Function<&XalLoggerLogLevel::ToInt>{}, "ToInt"},
    {Field<&XalLoggerLogLevel::Verbose>{}, "Verbose", JFieldID::PUBLIC | JFieldID::STATIC},
    {Field<&XalLoggerLogLevel::Information>{}, "Information", JFieldID::PUBLIC | JFieldID::STATIC},
    {Field<&XalLoggerLogLevel::Important>{}, "Important", JFieldID::PUBLIC | JFieldID::STATIC},
    {Field<&XalLoggerLogLevel::Warning>{}, "Warning", JFieldID::PUBLIC | JFieldID::STATIC},
    {Field<&XalLoggerLogLevel::Error>{}, "Error", JFieldID::PUBLIC | JFieldID::STATIC},
    {Field<&XalLoggerLogLevel::VALUES_>{}, "$VALUES", JFieldID::PRIVATE | JFieldID::STATIC},
    END_NATIVE_DESCRIPTOR

    BEGIN_NATIVE_DESCRIPTOR(XalLogEntry){Constructor<XalLogEntry, std::shared_ptr<XalLoggerLogLevel>, std::shared_ptr<FakeJni::JString>>{}},
    {Function<&XalLogEntry::Level>{}, "Level"},
    {Function<&XalLogEntry::Message>{}, "Message"},
    {Field<&XalLogEntry::m_level>{}, "m_level", JFieldID::PRIVATE},
    {Field<&XalLogEntry::m_message>{}, "m_message", JFieldID::PRIVATE},
    END_NATIVE_DESCRIPTOR

    BEGIN_NATIVE_DESCRIPTOR(XalLogger){Constructor<XalLogger, std::shared_ptr<FakeJni::JString>>{}},
    {Function<&XalLogger::Timestamp>{}, "Timestamp"},
    {Function<&XalLogger::nativeLogBatch>{}, "nativeLogBatch", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&XalLogger::Log>{}, "Log"},
    {Function<&XalLogger::Error>{}, "Error"},
    {Function<&XalLogger::Flush>{}, "Flush"},
    {Function<&XalLogger::Important>{}, "Important"},
    {Function<&XalLogger::Information>{}, "Information"},
    {Function<&XalLogger::Verbose>{}, "Verbose"},
    {Function<&XalLogger::Warning>{}, "Warning"},
    {Function<&XalLogger::close>{}, "close"},
    {Field<&XalLogger::TAG>{}, "TAG", JFieldID::PRIVATE | JFieldID::STATIC},
    {Field<&XalLogger::m_subArea>{}, "m_subArea", JFieldID::PRIVATE},
    {Field<&XalLogger::m_leastVerboseLevel>{}, "m_leastVerboseLevel", JFieldID::PRIVATE},
    END_NATIVE_DESCRIPTOR

    // The guest calls these statically (android.util.Base64.decode,
    // java.util.Arrays.copyOfRange, java.security.Signature.getInstance).
    // Without the STATIC modifier fake-jni registers them as instance
    // methods, GetStaticMethodID then cannot resolve them and the call
    // silently returns null.
    BEGIN_NATIVE_DESCRIPTOR(JBase64){Function<&JBase64::decode>{}, "decode", JMethodID::PUBLIC | JMethodID::STATIC},
    {Field<&JBase64::DEFAULT>{}, "DEFAULT", JFieldID::PUBLIC | JFieldID::STATIC},
    END_NATIVE_DESCRIPTOR

    BEGIN_NATIVE_DESCRIPTOR(Arrays){Function<&Arrays::copyOfRange>{}, "copyOfRange", JMethodID::PUBLIC | JMethodID::STATIC},
    END_NATIVE_DESCRIPTOR

    BEGIN_NATIVE_DESCRIPTOR(PublicKey)
END_NATIVE_DESCRIPTOR

BEGIN_NATIVE_DESCRIPTOR(Signature){Function<&Signature::initVerify>{}, "initVerify"},
    {Function<&Signature::verify>{}, "verify"},
    {Function<&Signature::update>{}, "update"},
    {Function<&Signature::getInstance>{}, "getInstance", JMethodID::PUBLIC | JMethodID::STATIC},
    END_NATIVE_DESCRIPTOR

    BEGIN_NATIVE_DESCRIPTOR(KeySpec)
    END_NATIVE_DESCRIPTOR

    BEGIN_NATIVE_DESCRIPTOR(X509EncodedKeySpec){Constructor<X509EncodedKeySpec, std::shared_ptr<FakeJni::JByteArray>>{}},
    END_NATIVE_DESCRIPTOR

    BEGIN_NATIVE_DESCRIPTOR(KeyFactory){Function<&KeyFactory::getInstance>{}, "getInstance", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&KeyFactory::generatePublic>{}, "generatePublic"},
    END_NATIVE_DESCRIPTOR

    BEGIN_NATIVE_DESCRIPTOR(FMOD){Function<&FMOD::checkInit>{}, "checkInit", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&FMOD::supportsAAudio>{}, "supportsAAudio", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&FMOD::supportsLowLatency>{}, "supportsLowLatency", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&FMOD::getAssetManager>{}, "getAssetManager", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&FMOD::getAudioDevices>{}, "getAudioDevices", JMethodID::PUBLIC | JMethodID::STATIC},
    END_NATIVE_DESCRIPTOR

    BEGIN_NATIVE_DESCRIPTOR(AssetManager)
END_NATIVE_DESCRIPTOR

BEGIN_NATIVE_DESCRIPTOR(AndroidJniHelperMultiplayer){Function<&AndroidJniHelperMultiplayer::createUUID>{}, "createUUID", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&AndroidJniHelperMultiplayer::getDefaultLanguage>{}, "getDefaultLanguage", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&AndroidJniHelperMultiplayer::executeWebRequest>{}, "executeWebRequest", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&AndroidJniHelperMultiplayer::getBufferFromFile>{}, "getBufferFromFile", JMethodID::PUBLIC | JMethodID::STATIC},
    END_NATIVE_DESCRIPTOR

BEGIN_NATIVE_DESCRIPTOR(EventTracerHelperMultiplayer){Function<&EventTracerHelperMultiplayer::getPlayFabEventCommonFields>{}, "getPlayFabEventCommonFields", JMethodID::PUBLIC | JMethodID::STATIC},
    END_NATIVE_DESCRIPTOR

// NOTE: instance fields are deliberately NOT registered on AgsdkConfig.
// The port creates the Config object via NewObject, which yields a plain
// jnivm::Object, and the instance-property getter does
// dynamic_cast<AgsdkConfig*>(obj) -> throws "Invalid Reference, Unexpected
// Type" -> unhandled C++ exception (0xC0000409). An unregistered field
// lookup safely degrades to "Invoked Unknown Field Getter" (returns 0).
BEGIN_NATIVE_DESCRIPTOR(AgsdkConfig){Constructor<AgsdkConfig>{}},
    END_NATIVE_DESCRIPTOR

BEGIN_NATIVE_DESCRIPTOR(HashMap)
END_NATIVE_DESCRIPTOR

BEGIN_NATIVE_DESCRIPTOR(Intent)
END_NATIVE_DESCRIPTOR

BEGIN_NATIVE_DESCRIPTOR(IBinder)
END_NATIVE_DESCRIPTOR

BEGIN_NATIVE_DESCRIPTOR(View){Function<&View::getWindowToken>{}, "getWindowToken"},
END_NATIVE_DESCRIPTOR

BEGIN_NATIVE_DESCRIPTOR(Window){Function<&Window::getDecorView>{}, "getDecorView"},
END_NATIVE_DESCRIPTOR

BEGIN_NATIVE_DESCRIPTOR(Insets){Constructor<Insets>{}},
    {Field<&Insets::left>{}, "left", JFieldID::PUBLIC},
    {Field<&Insets::right>{}, "right", JFieldID::PUBLIC},
    {Field<&Insets::top>{}, "top", JFieldID::PUBLIC},
    {Field<&Insets::bottom>{}, "bottom", JFieldID::PUBLIC},
END_NATIVE_DESCRIPTOR

BEGIN_NATIVE_DESCRIPTOR(WindowInsetsCompatType){Function<&WindowInsetsCompatType::statusBars>{}, "statusBars", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&WindowInsetsCompatType::navigationBars>{}, "navigationBars", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&WindowInsetsCompatType::captionBar>{}, "captionBar", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&WindowInsetsCompatType::ime>{}, "ime", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&WindowInsetsCompatType::systemBars>{}, "systemBars", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&WindowInsetsCompatType::systemGestures>{}, "systemGestures", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&WindowInsetsCompatType::mandatorySystemGestures>{}, "mandatorySystemGestures", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&WindowInsetsCompatType::tappableElement>{}, "tappableElement", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&WindowInsetsCompatType::displayCutout>{}, "displayCutout", JMethodID::PUBLIC | JMethodID::STATIC},
END_NATIVE_DESCRIPTOR

BEGIN_NATIVE_DESCRIPTOR(LocaleList){Function<&LocaleList::size>{}, "size"},
    {Function<&LocaleList::isEmpty>{}, "isEmpty"},
    {Function<&LocaleList::get>{}, "get"},
    {Function<&LocaleList::getDefault>{}, "getDefault", JMethodID::PUBLIC | JMethodID::STATIC},
    {Function<&LocaleList::getEmptyLocaleList>{}, "getEmptyLocaleList", JMethodID::PUBLIC | JMethodID::STATIC},
END_NATIVE_DESCRIPTOR

// LYRA 2026-12-02: the guest reads the Configuration field set (uiMode,
// touchscreen, smallestScreenWidthDp, screenWidthDp, screenLayout,
// screenHeightDp, orientation, navigation, navigationHidden, mnc, mcc,
// keyboard, keyboardHidden, hardKeyboardHidden, fontScale, densityDpi,
// colorMode) through com/google/androidgamesdk/Config.  The fields were left
// unregistered, so all 17 reads fell through to "Invoked Unknown Field
// Getter" (0) and the guest saw an all-zero Configuration (densityDpi=0,
// screenWidthDp=0, orientation=0, ... - none of which is a legal value).
// Registering them resolves every one of those lookups.
//
// The cast is safe: the port hands the guest an object created by
// NewObject("com/google/androidgamesdk/Config", "<init>"), and the
// Constructor<AgsdkConfig> hook answers that with a real AgsdkConfig
// instance.  AgsdkConfig derives from Configuration (activity_thread.h), so
// the instance-property getter's dynamic_cast<Configuration*>(obj) succeeds.
// (The AgsdkConfig note above is stale - it predates that derivation.)
BEGIN_NATIVE_DESCRIPTOR(Configuration){Constructor<Configuration>{}},
    {Function<&Configuration::getLocales>{}, "getLocales"},
    {Function<&Configuration::setLocales>{}, "setLocales"},
    {Field<&Configuration::colorMode>{}, "colorMode", JFieldID::PUBLIC},
    {Field<&Configuration::densityDpi>{}, "densityDpi", JFieldID::PUBLIC},
    {Field<&Configuration::fontScale>{}, "fontScale", JFieldID::PUBLIC},
    {Field<&Configuration::fontWeightAdjustment>{}, "fontWeightAdjustment", JFieldID::PUBLIC},
    {Field<&Configuration::hardKeyboardHidden>{}, "hardKeyboardHidden", JFieldID::PUBLIC},
    {Field<&Configuration::keyboard>{}, "keyboard", JFieldID::PUBLIC},
    {Field<&Configuration::keyboardHidden>{}, "keyboardHidden", JFieldID::PUBLIC},
    {Field<&Configuration::mcc>{}, "mcc", JFieldID::PUBLIC},
    {Field<&Configuration::mnc>{}, "mnc", JFieldID::PUBLIC},
    {Field<&Configuration::navigation>{}, "navigation", JFieldID::PUBLIC},
    {Field<&Configuration::navigationHidden>{}, "navigationHidden", JFieldID::PUBLIC},
    {Field<&Configuration::orientation>{}, "orientation", JFieldID::PUBLIC},
    {Field<&Configuration::screenHeightDp>{}, "screenHeightDp", JFieldID::PUBLIC},
    {Field<&Configuration::screenLayout>{}, "screenLayout", JFieldID::PUBLIC},
    {Field<&Configuration::screenWidthDp>{}, "screenWidthDp", JFieldID::PUBLIC},
    {Field<&Configuration::smallestScreenWidthDp>{}, "smallestScreenWidthDp", JFieldID::PUBLIC},
    {Field<&Configuration::touchscreen>{}, "touchscreen", JFieldID::PUBLIC},
    {Field<&Configuration::uiMode>{}, "uiMode", JFieldID::PUBLIC},
END_NATIVE_DESCRIPTOR

BEGIN_NATIVE_DESCRIPTOR(MotionEvent){Function<&MotionEvent::getAction>{}, "getAction"},
    {Function<&MotionEvent::getActionButton>{}, "getActionButton"},
    {Function<&MotionEvent::getAxisValue>{}, "getAxisValue"},
    {Function<&MotionEvent::getButtonState>{}, "getButtonState"},
    {Function<&MotionEvent::getClassification>{}, "getClassification"},
    {Function<&MotionEvent::getDeviceId>{}, "getDeviceId"},
    {Function<&MotionEvent::getDownTime>{}, "getDownTime"},
    {Function<&MotionEvent::getEdgeFlags>{}, "getEdgeFlags"},
    {Function<&MotionEvent::getEventTime>{}, "getEventTime"},
    {Function<&MotionEvent::getFlags>{}, "getFlags"},
    {Function<&MotionEvent::getHistorySize>{}, "getHistorySize"},
    {Function<&MotionEvent::getHistoricalEventTime>{}, "getHistoricalEventTime"},
    {Function<&MotionEvent::getHistoricalAxisValue>{}, "getHistoricalAxisValue"},
    {Function<&MotionEvent::getMetaState>{}, "getMetaState"},
    {Function<&MotionEvent::getPointerCount>{}, "getPointerCount"},
    {Function<&MotionEvent::getPointerId>{}, "getPointerId"},
    {Function<&MotionEvent::getRawX>{}, "getRawX"},
    {Function<&MotionEvent::getRawY>{}, "getRawY"},
    {Function<&MotionEvent::getSource>{}, "getSource"},
    {Function<&MotionEvent::getToolType>{}, "getToolType"},
    {Function<&MotionEvent::getXPrecision>{}, "getXPrecision"},
    {Function<&MotionEvent::getYPrecision>{}, "getYPrecision"},
END_NATIVE_DESCRIPTOR

BEGIN_NATIVE_DESCRIPTOR(KeyEvent){Function<&KeyEvent::getAction>{}, "getAction"},
    {Function<&KeyEvent::getDeviceId>{}, "getDeviceId"},
    {Function<&KeyEvent::getDownTime>{}, "getDownTime"},
    {Function<&KeyEvent::getEventTime>{}, "getEventTime"},
    {Function<&KeyEvent::getFlags>{}, "getFlags"},
    {Function<&KeyEvent::getKeyCode>{}, "getKeyCode"},
    {Function<&KeyEvent::getMetaState>{}, "getMetaState"},
    {Function<&KeyEvent::getModifiers>{}, "getModifiers"},
    {Function<&KeyEvent::getRepeatCount>{}, "getRepeatCount"},
    {Function<&KeyEvent::getScanCode>{}, "getScanCode"},
    {Function<&KeyEvent::getSource>{}, "getSource"},
    {Function<&KeyEvent::getUnicodeChar>{}, "getUnicodeChar"},
END_NATIVE_DESCRIPTOR

BEGIN_NATIVE_DESCRIPTOR(DateTimeHelper){Function<&DateTimeHelper::Is24HourTimeFormat>{}, "Is24HourTimeFormat", JMethodID::PUBLIC | JMethodID::STATIC},
END_NATIVE_DESCRIPTOR

BEGIN_NATIVE_DESCRIPTOR(AchievementsClient)
END_NATIVE_DESCRIPTOR

// LYRA 2026-12-02: the class PlayGames.getGamesSignInClient() returns.
BEGIN_NATIVE_DESCRIPTOR(GamesSignInClient)
    // The DEX declares isAuthenticated() as an *instance* method returning a
    // GMS Task ("Unresolved symbol, Class=`com/google/android/gms/games/
    // GamesSignInClient`, Method=`isAuthenticated`").
    {Function<&GamesSignInClient::isAuthenticated>{}, "isAuthenticated"},
END_NATIVE_DESCRIPTOR

// LYRA 2026-12-02: the GMS task API (classes.dex).
BEGIN_NATIVE_DESCRIPTOR(Task){Function<&Task::isComplete>{}, "isComplete"},
    {Function<&Task::isSuccessful>{}, "isSuccessful"},
    {Function<&Task::isCanceled>{}, "isCanceled"},
    {Function<&Task::getResult>{}, "getResult"},
    {Function<&Task::getException>{}, "getException"},
    {Function<&Task::addOnCompleteListener>{}, "addOnCompleteListener"},
    {Function<&Task::addOnSuccessListener>{}, "addOnSuccessListener"},
    {Function<&Task::addOnFailureListener>{}, "addOnFailureListener"},
    {Function<&Task::addOnCanceledListener>{}, "addOnCanceledListener"},
END_NATIVE_DESCRIPTOR

BEGIN_NATIVE_DESCRIPTOR(OnCompleteListener){Function<&OnCompleteListener::onComplete>{}, "onComplete"},
END_NATIVE_DESCRIPTOR

BEGIN_NATIVE_DESCRIPTOR(OnSuccessListener){Function<&OnSuccessListener::onSuccess>{}, "onSuccess"},
END_NATIVE_DESCRIPTOR

BEGIN_NATIVE_DESCRIPTOR(OnFailureListener){Function<&OnFailureListener::onFailure>{}, "onFailure"},
END_NATIVE_DESCRIPTOR

BEGIN_NATIVE_DESCRIPTOR(OnCanceledListener){Function<&OnCanceledListener::onCanceled>{}, "onCanceled"},
END_NATIVE_DESCRIPTOR

// LYRA 2026-12-02: the GMS "native callback" helper (classes.dex).
BEGIN_NATIVE_DESCRIPTOR(NativeOnCompleteListener){Constructor<NativeOnCompleteListener, JLong>{}},
    {Field<&NativeOnCompleteListener::zza>{}, "zza", JFieldID::PUBLIC},
    {Function<&NativeOnCompleteListener::onComplete>{}, "onComplete"},
    // createAndAddCallback is a *static* method in the DEX.
    {Function<&NativeOnCompleteListener::createAndAddCallback>{}, "createAndAddCallback", JMethodID::PUBLIC | JMethodID::STATIC},
END_NATIVE_DESCRIPTOR

// LYRA 2026-12-02: java/lang/Exception - a boot-classpath class the port has
// to provide for the GMS Task API's getException()/onFailure() signatures.
BEGIN_NATIVE_DESCRIPTOR(JavaException){Function<&JavaException::getMessage>{}, "getMessage"},
END_NATIVE_DESCRIPTOR

BEGIN_NATIVE_DESCRIPTOR(PlayGames){Function<&PlayGames::getAchievementsClient>{}, "getAchievementsClient", JMethodID::PUBLIC | JMethodID::STATIC},
    // LYRA 2026-12-02: the guest asks PlayGames for a Play Games sign-in
    // client.  The port had no entry, so the lookup failed ("Unresolved
    // symbol, Class=`com/google/android/gms/games/PlayGames`,
    // StaticMethod=`getGamesSignInClient`") and the call degenerated into
    // "Call Unknown Static Function" (returns null).  Play Games is a Google
    // service and does not exist on the Windows port, so the stub only has to
    // satisfy the JNI contract: a valid object whose methods answer with the
    // default value.
    {Function<&PlayGames::getGamesSignInClient>{}, "getGamesSignInClient", JMethodID::PUBLIC | JMethodID::STATIC},
END_NATIVE_DESCRIPTOR

BEGIN_NATIVE_DESCRIPTOR(HttpResponseMultiplayer){Function<&HttpResponseMultiplayer::getStatusCode>{}, "getStatusCode"},
    {Function<&HttpResponseMultiplayer::getResponseBody>{}, "getResponseBody"},
END_NATIVE_DESCRIPTOR

BEGIN_NATIVE_DESCRIPTOR(BrazeManager){Function<&BrazeManager::setBrazeID>{}, "setBrazeID"},
    {Function<&BrazeManager::isBrazeSDKDisabled>{}, "isBrazeSDKDisabled"},
    {Function<&BrazeManager::enableBrazeSDK>{}, "enableBrazeSDK"},
    {Function<&BrazeManager::disableBrazeSDK>{}, "disableBrazeSDK"},
END_NATIVE_DESCRIPTOR

BEGIN_NATIVE_DESCRIPTOR(AppExitInfoHelper){Function<&AppExitInfoHelper::readyForAppExitInfo>{}, "readyForAppExitInfo"},
END_NATIVE_DESCRIPTOR

BEGIN_NATIVE_DESCRIPTOR(CrashManager)
    // LYRA 2026-12-02: the guest's native code calls these three methods and the port
    // had none of them, so each call fell through to "Call Unknown Member Function" and
    // threw a host C++ exception (0x20474343) into the guest's game thread.
    // The DEX declares all three as *instance* methods - no STATIC modifier here.
    {Function<&CrashManager::getCrashUploadURI>{}, "getCrashUploadURI"},
    {Function<&CrashManager::getExceptionUploadURI>{}, "getExceptionUploadURI"},
    {Function<&CrashManager::uploadCrashFile>{}, "uploadCrashFile"},
END_NATIVE_DESCRIPTOR

BEGIN_NATIVE_DESCRIPTOR(ThermalMonitor)
END_NATIVE_DESCRIPTOR

BEGIN_NATIVE_DESCRIPTOR(BatteryMonitor)
END_NATIVE_DESCRIPTOR

BEGIN_NATIVE_DESCRIPTOR(AudioDeviceInfo)
END_NATIVE_DESCRIPTOR

#ifdef MCPELAUNCHER_NO_XBOXLIVE
BEGIN_NATIVE_DESCRIPTOR(LocalStorageStub){Function<&LocalStorageStub::getPath>{}, "getPath", JMethodID::PUBLIC | JMethodID::STATIC},
END_NATIVE_DESCRIPTOR
#endif