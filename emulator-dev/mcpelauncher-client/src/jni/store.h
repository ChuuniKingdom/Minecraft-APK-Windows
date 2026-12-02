#pragma once

#include <fake-jni/fake-jni.h>

class StoreListener : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("com/mojang/minecraftpe/store/StoreListener")
};

class Product : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("com/mojang/minecraftpe/store/Product")

    Product() {
        mId = std::make_shared<FakeJni::JString>("");
        mPrice = std::make_shared<FakeJni::JString>("");
        mCurrencyCode = std::make_shared<FakeJni::JString>("");
        mUnformattedPrice = std::make_shared<FakeJni::JString>("");
    }

    std::shared_ptr<FakeJni::JString> mId;
    std::shared_ptr<FakeJni::JString> mPrice;
    std::shared_ptr<FakeJni::JString> mCurrencyCode;
    std::shared_ptr<FakeJni::JString> mUnformattedPrice;
};

class Purchase : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("com/mojang/minecraftpe/store/Purchase")

    Purchase() {
        mProductId = std::make_shared<FakeJni::JString>("");
        mReceipt = std::make_shared<FakeJni::JString>("");
        mPlatformPurchaseId = std::make_shared<FakeJni::JString>("");
        mPurchaseActive = true;
    }

    std::shared_ptr<FakeJni::JString> mProductId;
    std::shared_ptr<FakeJni::JString> mReceipt;
    std::shared_ptr<FakeJni::JString> mPlatformPurchaseId;
    FakeJni::JBoolean mPurchaseActive;
};

class ExtraLicenseResponseData : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("com/mojang/minecraftpe/store/ExtraLicenseResponseData")

    FakeJni::JLong getValidationTime() {
        return 60000;
    }
    FakeJni::JLong getRetryUntilTime() {
        return 0;
    }
    FakeJni::JLong getRetryAttempts() {
        return 0;
    }
};

// The DEX declares every StoreListener callback twice: a *public* shape that
// the guest's native code calls, and a *native* shape that additionally takes
// the listener's native pointer.  The port implements the public shape and
// forwards to the guest's native shape (see jni_support.cpp, which registers
// the J-prefixed descriptors against the guest's own libminecraftpe.so
// exports).
class NativeStoreListener : public StoreListener {
public:
    DEFINE_CLASS_NAME("com/mojang/minecraftpe/store/NativeStoreListener", StoreListener)

    FakeJni::JLong nativePtr;

    // ARGENT atfix11: the guest constructs this via <init>(J) but passes a
    // null StoreListener to StoreFactory.createGooglePlayStore, so the
    // dynamic_pointer_cast<NativeStoreListener> there fails and
    // onStoreInitialized is never delivered. Remember the most recent
    // instance so the store can still reach the guest through it.
    static std::shared_ptr<NativeStoreListener> lastCreated;

    NativeStoreListener(FakeJni::JLong nativePtr);

    void onStoreInitialized(bool available);

    void onPurchaseCanceled(std::shared_ptr<FakeJni::JString> message);

    void onPurchaseFailed(std::shared_ptr<FakeJni::JString> message);

    void onPurchasePending(std::shared_ptr<FakeJni::JString> message);

    void onPurchasePlatformStoreFailed(std::shared_ptr<FakeJni::JString> message, std::shared_ptr<FakeJni::JString> platformMessage);

    void onPurchaseSuccessful(std::shared_ptr<FakeJni::JString> productId, std::shared_ptr<FakeJni::JString> receipt, std::shared_ptr<FakeJni::JString> signature);

    void onQueryProductsFail();

    void onQueryProductsSuccess(std::shared_ptr<FakeJni::JArray<Product>> products);

    void onQueryPurchasesFail();

    void onQueryPurchasesSuccess(std::shared_ptr<FakeJni::JArray<Purchase>> purchases);
};

// ARGENT atfix11: replacement for Constructor<NativeStoreListener, JLong> that
// also records the new instance in NativeStoreListener::lastCreated. Registered
// as the "<init>" hook, same shape as Constructor<U, Args...>::ctr.
struct NativeStoreListenerCtor {
    static std::shared_ptr<NativeStoreListener> ctr(FakeJni::JLong nativePtr) {
        auto self = std::make_shared<NativeStoreListener>(nativePtr);
        NativeStoreListener::lastCreated = self;
        return self;
    }
};

class Store : public FakeJni::JObject {
    bool _hasVerifiedLicense = false;
    // The guest hands us a StoreListener; it is normally a NativeStoreListener
    // but the port must not assume that, so the base type is kept here and
    // the callbacks are dispatched through a checked downcast.
    std::shared_ptr<StoreListener> storeListener;

public:
    DEFINE_CLASS_NAME("com/mojang/minecraftpe/store/Store")

    explicit Store(std::shared_ptr<StoreListener> storeListener, bool _hasVerifiedLicense);

    // Returns the listener as a NativeStoreListener, or nullptr when the
    // guest handed us some other StoreListener implementation.
    std::shared_ptr<NativeStoreListener> nativeListener() const;

    FakeJni::JBoolean receivedLicenseResponse();

    FakeJni::JBoolean hasVerifiedLicense();

    std::shared_ptr<FakeJni::JString> getStoreId();
    std::shared_ptr<FakeJni::JString> getProductSkuPrefix();
    std::shared_ptr<FakeJni::JString> getRealmsSkuPrefix();
    std::shared_ptr<ExtraLicenseResponseData> getExtraLicenseData();
    void queryProducts(std::shared_ptr<FakeJni::JArray<FakeJni::JString>>);
    void purchase(std::shared_ptr<FakeJni::JString>, FakeJni::JBoolean, std::shared_ptr<FakeJni::JString>);
    void purchaseGame();
    void acknowledgePurchase(std::shared_ptr<FakeJni::JString>, std::shared_ptr<FakeJni::JString>);
    void queryPurchases();
    void destructor();
};

class NotificationListenerService : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("com/mojang/minecraftpe/NotificationListenerService")
    static std::shared_ptr<FakeJni::JString> getDeviceRegistrationToken() {
        return std::make_shared<FakeJni::JString>("ebe97d6c-5b83-11ec-9193-9fbef390d94b");
    }
};

class StoreFactory : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("com/mojang/minecraftpe/store/StoreFactory")

    static bool hasVerifiedGooglePlayStoreLicense;
    static bool hasVerifiedAmazonAppStoreLicense;
    static std::shared_ptr<Store> createGooglePlayStore(std::shared_ptr<FakeJni::JString> googlePlayLicenseKey, std::shared_ptr<StoreListener> storeListener);
    static std::shared_ptr<Store> createAmazonAppStore(std::shared_ptr<StoreListener> storeListener);
};
