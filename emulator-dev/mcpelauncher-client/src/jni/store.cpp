#include "store.h"
#include <log.h>

std::shared_ptr<NativeStoreListener> NativeStoreListener::lastCreated;

NativeStoreListener::NativeStoreListener(FakeJni::JLong nativePtr) : nativePtr(nativePtr) {
    Log::info("Store", "NativeStoreListener ctor nativePtr=%lld", (long long)nativePtr);
}

// Every callback below implements the *public* (non-J) shape that the guest's
// native code calls and forwards it to the guest's *native* (J-prefixed)
// shape, which libminecraftpe.so implements itself.

void NativeStoreListener::onStoreInitialized(bool available) {
    auto method = getClass().getMethod("(JZ)V", "onStoreInitialized");
    FakeJni::LocalFrame frame;
    method->invoke(frame.getJniEnv(), this, nativePtr, available);
}

void NativeStoreListener::onPurchaseCanceled(std::shared_ptr<FakeJni::JString> message) {
    auto method = getClass().getMethod("(JLjava/lang/String;)V", "onPurchaseCanceled");
    FakeJni::LocalFrame frame;
    method->invoke(frame.getJniEnv(), this, nativePtr, frame.getJniEnv().createLocalReference(message));
}

void NativeStoreListener::onPurchaseFailed(std::shared_ptr<FakeJni::JString> message) {
    auto method = getClass().getMethod("(JLjava/lang/String;)V", "onPurchaseFailed");
    FakeJni::LocalFrame frame;
    method->invoke(frame.getJniEnv(), this, nativePtr, frame.getJniEnv().createLocalReference(message));
}

void NativeStoreListener::onPurchasePending(std::shared_ptr<FakeJni::JString> message) {
    auto method = getClass().getMethod("(JLjava/lang/String;)V", "onPurchasePending");
    FakeJni::LocalFrame frame;
    method->invoke(frame.getJniEnv(), this, nativePtr, frame.getJniEnv().createLocalReference(message));
}

void NativeStoreListener::onPurchasePlatformStoreFailed(std::shared_ptr<FakeJni::JString> message, std::shared_ptr<FakeJni::JString> platformMessage) {
    auto method = getClass().getMethod("(JLjava/lang/String;Ljava/lang/String;)V", "onPurchasePlatformStoreFailed");
    FakeJni::LocalFrame frame;
    method->invoke(frame.getJniEnv(), this, nativePtr,
                   frame.getJniEnv().createLocalReference(message),
                   frame.getJniEnv().createLocalReference(platformMessage));
}

void NativeStoreListener::onPurchaseSuccessful(std::shared_ptr<FakeJni::JString> productId, std::shared_ptr<FakeJni::JString> receipt, std::shared_ptr<FakeJni::JString> signature) {
    auto method = getClass().getMethod("(JLjava/lang/String;Ljava/lang/String;Ljava/lang/String;)V", "onPurchaseSuccessful");
    FakeJni::LocalFrame frame;
    method->invoke(frame.getJniEnv(), this, nativePtr,
                   frame.getJniEnv().createLocalReference(productId),
                   frame.getJniEnv().createLocalReference(receipt),
                   frame.getJniEnv().createLocalReference(signature));
}

void NativeStoreListener::onQueryProductsFail() {
    auto method = getClass().getMethod("(J)V", "onQueryProductsFail");
    FakeJni::LocalFrame frame;
    method->invoke(frame.getJniEnv(), this, nativePtr);
}

void NativeStoreListener::onQueryProductsSuccess(std::shared_ptr<FakeJni::JArray<Product>> products) {
    auto method = getClass().getMethod("(J[Lcom/mojang/minecraftpe/store/Product;)V", "onQueryProductsSuccess");
    FakeJni::LocalFrame frame;
    method->invoke(frame.getJniEnv(), this, nativePtr, frame.getJniEnv().createLocalReference(products));
}

void NativeStoreListener::onQueryPurchasesFail() {
    auto method = getClass().getMethod("(J)V", "onQueryPurchasesFail");
    FakeJni::LocalFrame frame;
    method->invoke(frame.getJniEnv(), this, nativePtr);
}

void NativeStoreListener::onQueryPurchasesSuccess(std::shared_ptr<FakeJni::JArray<Purchase>> purchases) {
    auto method = getClass().getMethod("(J[Lcom/mojang/minecraftpe/store/Purchase;)V", "onQueryPurchasesSuccess");
    FakeJni::LocalFrame frame;
    method->invoke(frame.getJniEnv(), this, nativePtr, frame.getJniEnv().createLocalReference(purchases));
}

Store::Store(std::shared_ptr<StoreListener> storeListener, bool _hasVerifiedLicense) {
    this->_hasVerifiedLicense = _hasVerifiedLicense;
    this->storeListener = storeListener;
    auto listener = nativeListener();
    if(listener) {
        listener->onStoreInitialized(true);
    } else {
        Log::info("Store", "Store created without a NativeStoreListener");
    }
}

std::shared_ptr<NativeStoreListener> Store::nativeListener() const {
    auto listener = std::dynamic_pointer_cast<NativeStoreListener>(storeListener);
    if (!listener) {
        // ARGENT atfix11: the guest passes a null StoreListener to
        // StoreFactory.createGooglePlayStore, so the downcast fails and
        // onStoreInitialized was never delivered (the 39% loading stall).
        // Fall back to the most recently constructed NativeStoreListener.
        listener = NativeStoreListener::lastCreated;
        Log::info("Store", "atfix11: downcast failed (storeListener=%p), using lastCreated=%p",
                  (void*)storeListener.get(), (void*)listener.get());
    }
    return listener;
}

FakeJni::JBoolean Store::receivedLicenseResponse() {
    return true;
}

FakeJni::JBoolean Store::hasVerifiedLicense() {
    return _hasVerifiedLicense;
}

std::shared_ptr<FakeJni::JString> Store::getStoreId() {
    return std::make_shared<FakeJni::JString>("android.googleplay");
}

std::shared_ptr<FakeJni::JString> Store::getProductSkuPrefix() {
    // Must not be null: the guest dereferences the result without checking.
    // The DEX holds the product/realm SKU ids as complete literals
    // ("realms.subscription.monthly.10player.01" and friends), so an empty
    // prefix reproduces the ids the guest expects.
    return std::make_shared<FakeJni::JString>("");
}

std::shared_ptr<FakeJni::JString> Store::getRealmsSkuPrefix() {
    // Must not be null: the guest dereferences the result without checking.
    return std::make_shared<FakeJni::JString>("");
}

std::shared_ptr<ExtraLicenseResponseData> Store::getExtraLicenseData() {
    return std::make_shared<ExtraLicenseResponseData>();
}

void Store::queryProducts(std::shared_ptr<FakeJni::JArray<FakeJni::JString>> arg0) {
    auto products = std::make_shared<FakeJni::JArray<Product>>(arg0 ? arg0->getSize() : 0);
    if(arg0) {
        for(int i = 0; i < arg0->getSize(); i++) {
            auto product = std::make_shared<Product>();
            product->mId = (*arg0)[i];
            product->mPrice->append("10000#");
            product->mUnformattedPrice->append("10000#");
            product->mCurrencyCode->append("mcl");
            (*products)[i] = product;
        }
    }
    auto listener = nativeListener();
    if(listener) {
        listener->onQueryProductsSuccess(products);
    }
}

void Store::purchase(std::shared_ptr<FakeJni::JString> arg0, FakeJni::JBoolean arg1, std::shared_ptr<FakeJni::JString> arg2) {
    auto listener = nativeListener();
    if(listener) {
        listener->onPurchaseFailed(std::make_shared<FakeJni::JString>("Purchases are not supported in this port"));
    }
}

void Store::purchaseGame() {
    // There is no billing backend in the port, so the purchase is reported as
    // failed.  Answering is still required: the guest waits for a callback
    // before it leaves the purchase screen.
    Log::info("Store", "Store::purchaseGame - no billing backend, reporting failure");
    auto listener = nativeListener();
    if(listener) {
        listener->onPurchaseFailed(std::make_shared<FakeJni::JString>("Purchases are not supported in this port"));
    }
}

void Store::acknowledgePurchase(std::shared_ptr<FakeJni::JString> arg0, std::shared_ptr<FakeJni::JString> arg1) {
}

void Store::queryPurchases() {
    auto listener = nativeListener();
    if(listener) {
        listener->onQueryPurchasesSuccess(std::make_shared<FakeJni::JArray<Purchase>>());
    }
}

void Store::destructor() {
}

bool StoreFactory::hasVerifiedGooglePlayStoreLicense = true;
bool StoreFactory::hasVerifiedAmazonAppStoreLicense = true;

std::shared_ptr<Store> StoreFactory::createGooglePlayStore(std::shared_ptr<FakeJni::JString> googlePlayLicenseKey, std::shared_ptr<StoreListener> storeListener) {
    Log::info("Store", "createGooglePlayStore: key=%s listener=%p",
              googlePlayLicenseKey ? googlePlayLicenseKey->asStdString().c_str() : "<null>",
              (void*)storeListener.get());
    // Never return null: the guest calls Store methods on the result without
    // a null check and a null store turns into a call on jnivm's "Invalid"
    // placeholder class.
    return std::make_shared<Store>(storeListener, hasVerifiedGooglePlayStoreLicense);
}

std::shared_ptr<Store> StoreFactory::createAmazonAppStore(std::shared_ptr<StoreListener> storeListener) {
    Log::info("Store", "createAmazonAppStore: listener=%p", (void*)storeListener.get());
    return std::make_shared<Store>(storeListener, hasVerifiedAmazonAppStoreLicense);
}
