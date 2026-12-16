// SPDX-License-Identifier: Apache-2.0
#define LOG_TAG "MalmoFingerprint"

#include <aidl/android/hardware/biometrics/common/BnCancellationSignal.h>
#include <aidl/android/hardware/biometrics/fingerprint/BnFingerprint.h>
#include <aidl/android/hardware/biometrics/fingerprint/BnSession.h>
#include <aidl/android/hardware/biometrics/fingerprint/BnSessionCallback.h>
#include <android/binder_manager.h>
#include <log/log.h>

#include <memory>
#include <string>
#include <utility>

#include "Illumination.h"
#include "Panel.h"

namespace malmo {
namespace fp = aidl::android::hardware::biometrics::fingerprint;
using aidl::android::hardware::biometrics::common::BnCancellationSignal;
using aidl::android::hardware::biometrics::common::ICancellationSignal;
using aidl::android::hardware::biometrics::common::OperationContext;
using aidl::android::hardware::keymaster::HardwareAuthToken;
using ndk::ScopedAStatus;

// The original services continue to own sensor selection, secure enrollment,
// templates and vendor extensions. This wrapper owns Android pointer dispatch
// and illumination, as the EQE HIDL wrapper does for its stock backend.
class CancellationSignal final : public BnCancellationSignal {
  public:
    CancellationSignal(std::shared_ptr<ICancellationSignal> impl,
                       std::shared_ptr<Illumination> light)
        : mImpl(std::move(impl)), mLight(std::move(light)) {}

    ScopedAStatus cancel() override {
        auto status = mImpl->cancel();
        mLight->up();
        return status;
    }

  private:
    const std::shared_ptr<ICancellationSignal> mImpl;
    const std::shared_ptr<Illumination> mLight;
};

class SessionCallback final : public fp::BnSessionCallback {
  public:
    SessionCallback(const std::shared_ptr<fp::ISessionCallback>& impl,
                    std::shared_ptr<Illumination> light)
        : mImpl(impl), mLight(std::move(light)) {}

    ScopedAStatus onChallengeGenerated(int64_t challenge) override {
        return mImpl->onChallengeGenerated(challenge);
    }
    ScopedAStatus onChallengeRevoked(int64_t challenge) override {
        return mImpl->onChallengeRevoked(challenge);
    }
    ScopedAStatus onAcquired(fp::AcquiredInfo info, int32_t vendorCode) override {
        return mImpl->onAcquired(info, vendorCode);
    }

    ScopedAStatus onError(fp::Error error, int32_t vendorCode) override {
        mLight->up();
        return mImpl->onError(error, vendorCode);
    }
    ScopedAStatus onEnrollmentProgress(int32_t id, int32_t remaining) override {
        mLight->up();
        return mImpl->onEnrollmentProgress(id, remaining);
    }
    ScopedAStatus onAuthenticationSucceeded(int32_t id, const HardwareAuthToken& hat) override {
        mLight->up();
        return mImpl->onAuthenticationSucceeded(id, hat);
    }
    ScopedAStatus onAuthenticationFailed() override {
        mLight->up();
        return mImpl->onAuthenticationFailed();
    }
    ScopedAStatus onLockoutTimed(int64_t duration) override {
        mLight->up();
        return mImpl->onLockoutTimed(duration);
    }
    ScopedAStatus onLockoutPermanent() override {
        mLight->up();
        return mImpl->onLockoutPermanent();
    }
    ScopedAStatus onLockoutCleared() override {
        return mImpl->onLockoutCleared();
    }
    ScopedAStatus onInteractionDetected() override {
        mLight->up();
        return mImpl->onInteractionDetected();
    }
    ScopedAStatus onEnrollmentsEnumerated(const std::vector<int32_t>& ids) override {
        return mImpl->onEnrollmentsEnumerated(ids);
    }
    ScopedAStatus onEnrollmentsRemoved(const std::vector<int32_t>& ids) override {
        return mImpl->onEnrollmentsRemoved(ids);
    }
    ScopedAStatus onAuthenticatorIdRetrieved(int64_t id) override {
        return mImpl->onAuthenticatorIdRetrieved(id);
    }
    ScopedAStatus onAuthenticatorIdInvalidated(int64_t id) override {
        return mImpl->onAuthenticatorIdInvalidated(id);
    }
    ScopedAStatus onSessionClosed() override {
        mLight->up();
        return mImpl->onSessionClosed();
    }

  private:
    // The framework may expose a newer callback version than the stock V3
    // service. Forward its V3 methods without an exact-version delegator check.
    const std::shared_ptr<fp::ISessionCallback> mImpl;
    const std::shared_ptr<Illumination> mLight;
};

class Session final : public fp::ISessionDelegator {
  public:
    Session(const std::shared_ptr<fp::ISession>& impl, std::shared_ptr<Illumination> light)
        : ISessionDelegator(impl), mLight(std::move(light)) {}
    ~Session() override { mLight->up(); }

    ScopedAStatus enroll(const HardwareAuthToken& hat,
                         std::shared_ptr<ICancellationSignal>* signal) override {
        mLight->up();
        return wrapCancellation(ISessionDelegator::enroll(hat, signal), signal);
    }
    ScopedAStatus authenticate(int64_t id, std::shared_ptr<ICancellationSignal>* signal) override {
        mLight->up();
        return wrapCancellation(ISessionDelegator::authenticate(id, signal), signal);
    }
    ScopedAStatus detectInteraction(std::shared_ptr<ICancellationSignal>* signal) override {
        mLight->up();
        return wrapCancellation(ISessionDelegator::detectInteraction(signal), signal);
    }
    ScopedAStatus enrollWithContext(const HardwareAuthToken& hat, const OperationContext& context,
                                    std::shared_ptr<ICancellationSignal>* signal) override {
        mLight->up();
        return wrapCancellation(ISessionDelegator::enrollWithContext(hat, context, signal), signal);
    }
    ScopedAStatus authenticateWithContext(int64_t id, const OperationContext& context,
                                          std::shared_ptr<ICancellationSignal>* signal) override {
        mLight->up();
        return wrapCancellation(ISessionDelegator::authenticateWithContext(id, context, signal),
                                signal);
    }
    ScopedAStatus detectInteractionWithContext(const OperationContext& context,
                                               std::shared_ptr<ICancellationSignal>* signal) override {
        mLight->up();
        return wrapCancellation(ISessionDelegator::detectInteractionWithContext(context, signal),
                                signal);
    }
    ScopedAStatus onPointerDown(int32_t id, int32_t x, int32_t y, float minor, float major) override {
        mLight->down();
        return finishDown(ISessionDelegator::onPointerDown(id, x, y, minor, major));
    }
    ScopedAStatus onPointerDownWithContext(const fp::PointerContext& context) override {
        mLight->down();
        return finishDown(ISessionDelegator::onPointerDownWithContext(context));
    }
    ScopedAStatus onPointerUp(int32_t id) override {
        auto status = ISessionDelegator::onPointerUp(id);
        mLight->up();
        return status;
    }
    ScopedAStatus onPointerUpWithContext(const fp::PointerContext& context) override {
        auto status = ISessionDelegator::onPointerUpWithContext(context);
        mLight->up();
        return status;
    }
    ScopedAStatus onPointerCancelWithContext(const fp::PointerContext& context) override {
        // The stock implementations leave cancel empty; finish the sensor's
        // finger-up operation as well so neither backend remains in capture.
        auto status = ISessionDelegator::onPointerUpWithContext(context);
        mLight->up();
        return status;
    }
    ScopedAStatus setIgnoreDisplayTouches(bool ignore) override {
        if (ignore) mLight->up();
        return ISessionDelegator::setIgnoreDisplayTouches(ignore);
    }
    ScopedAStatus close() override {
        auto status = ISessionDelegator::close();
        mLight->up();
        return status;
    }

  private:
    ScopedAStatus finishDown(ScopedAStatus status) {
        if (!status.isOk()) mLight->up();
        return status;
    }
    ScopedAStatus wrapCancellation(ScopedAStatus status,
                                   std::shared_ptr<ICancellationSignal>* signal) {
        if (status.isOk() && *signal) {
            *signal = ndk::SharedRefBase::make<CancellationSignal>(*signal, mLight);
        } else {
            mLight->up();
        }
        return status;
    }
    const std::shared_ptr<Illumination> mLight;
};

class Fingerprint final : public fp::IFingerprintDelegator {
  public:
    explicit Fingerprint(const std::shared_ptr<fp::IFingerprint>& impl)
        : IFingerprintDelegator(impl) {}

    ScopedAStatus getSensorProps(std::vector<fp::SensorProps>* props) override {
        auto status = IFingerprintDelegator::getSensorProps(props);
        if (status.isOk()) {
            for (auto& prop : *props) {
                prop.halHandlesDisplayTouches = false;
                // Preserve the working SystemUI illumination/onUiReady flow.
                // Both stock services already advertise this as false.
                prop.halControlsIllumination = false;
            }
        }
        return status;
    }
    ScopedAStatus createSession(int32_t sensorId, int32_t userId,
                                const std::shared_ptr<fp::ISessionCallback>& callback,
                                std::shared_ptr<fp::ISession>* session) override {
        if (!callback) return ScopedAStatus::fromExceptionCode(EX_ILLEGAL_ARGUMENT);
        auto light = std::make_shared<Illumination>(setFodHbm);
        auto cb = ndk::SharedRefBase::make<SessionCallback>(callback, light);
        std::shared_ptr<fp::ISession> backend;
        auto status = IFingerprintDelegator::createSession(sensorId, userId, cb, &backend);
        if (!status.isOk()) return status;
        if (!backend) return ScopedAStatus::fromExceptionCode(EX_ILLEGAL_STATE);
        *session = ndk::SharedRefBase::make<Session>(backend, light);
        return status;
    }
};
}  // namespace malmo

// Only the two fingerprint executables redirect this registration import.
// Other vendor extension registrations pass through unchanged. Keeping the
// backend in-process avoids a second framework-visible fingerprint instance.
extern "C" binder_exception_t MServiceManager_addService(AIBinder* binder, const char* instance) {
    const std::string name = std::string(malmo::fp::IFingerprint::descriptor) + "/default";
    if (!instance || name != instance) return AServiceManager_addService(binder, instance);
    if (!binder) return EX_ILLEGAL_ARGUMENT;
    AIBinder_incStrong(binder);
    auto backend = malmo::fp::IFingerprint::fromBinder(ndk::SpAIBinder(binder));
    if (!backend) return EX_ILLEGAL_ARGUMENT;
    auto wrapper = ndk::SharedRefBase::make<malmo::Fingerprint>(backend);
    auto status = AServiceManager_addService(wrapper->asBinder().get(), instance);
    ALOGI("Registered shared Goodix/JIIOV fingerprint wrapper: %d", status);
    return status;
}
