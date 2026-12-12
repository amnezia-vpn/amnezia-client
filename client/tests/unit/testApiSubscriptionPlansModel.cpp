#include <QAbstractItemModelTester>
#include <QJsonArray>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTest>

#include "ui/models/api/apiSubscriptionPlansModel.h"

class TestApiSubscriptionPlansModel : public QObject
{
    Q_OBJECT

private:
    ApiSubscriptionPlansModel m_model;

    static QJsonObject createPlan(const QString &billingPeriod, const QString &priceLabel, double priceAmount,
                                  const QString &subtitle, bool recommended, const QString &checkoutUrl, bool isTrial,
                                  const QString &storeProductId, bool hasFreeTrial, int trialDays)
    {
        return { { "billing_period", billingPeriod },
                 { "price_label", priceLabel },
                 { "price_amount", priceAmount },
                 { "subtitle", subtitle },
                 { "recommended", recommended },
                 { "checkout_url", checkoutUrl },
                 { "is_trial", isTrial },
                 { "store_product_id", storeProductId },
                 { "has_free_trial", hasFreeTrial },
                 { "trial_days", trialDays } };
    }

    static QJsonArray createPlans()
    {
        return { createPlan("1 month", "$5.00", 5.0, "Monthly subscription", false, "https://example.com/monthly",
                            false, "monthly_product", false, 0),
                 createPlan("1 year", "$36.00", 36.0, "Annual subscription", true, "https://example.com/yearly", false,
                            "yearly_product", true, 7),
                 createPlan("Trial", "Free", 0.0, "Free trial", false, "", true, "trial_product", false, 0) };
    }

private slots:
    void init()
    {
        m_model.clear();
    }

    void initialState()
    {
        QCOMPARE(m_model.rowCount(), 0);
        QCOMPARE(m_model.rowCount(QModelIndex()), 0);

        QVERIFY(!m_model.data(m_model.index(0, 0), ApiSubscriptionPlansModel::BillingPeriodRole).isValid());

        QCOMPARE(m_model.planAt(0), QVariantMap());
        QCOMPARE(m_model.recommendedRowIndex(), 0);
        QVERIFY(!m_model.hasAnyFreeTrial());
        QCOMPARE(m_model.rowForStoreProductId("monthly_product"), -1);
    }

    void updateModel()
    {
        const QJsonArray plans = createPlans();

        QSignalSpy resetSpy(&m_model, &QAbstractItemModel::modelReset);
        QVERIFY(resetSpy.isValid());

        m_model.updateModel(plans);

        QCOMPARE(m_model.rowCount(), 3);
        QCOMPARE(resetSpy.count(), 1);

        QCOMPARE(m_model.data(m_model.index(0, 0), ApiSubscriptionPlansModel::BillingPeriodRole).toString(), QStringLiteral("1 month"));
        QCOMPARE(m_model.data(m_model.index(1, 0), ApiSubscriptionPlansModel::PriceAmountRole).toDouble(), 36.0);
        QCOMPARE(m_model.data(m_model.index(2, 0), ApiSubscriptionPlansModel::IsTrialRole).toBool(), true);
    }

    void allRolesReturnCorrectValues()
    {
        m_model.updateModel(createPlans());

        const QModelIndex index = m_model.index(1, 0);
        QVERIFY(index.isValid());

        QCOMPARE(m_model.data(index, ApiSubscriptionPlansModel::BillingPeriodRole).toString(), QStringLiteral("1 year"));
        QCOMPARE(m_model.data(index, ApiSubscriptionPlansModel::PriceLabelRole).toString(), QStringLiteral("$36.00"));
        QCOMPARE(m_model.data(index, ApiSubscriptionPlansModel::PriceAmountRole).toDouble(), 36.0);
        QCOMPARE(m_model.data(index, ApiSubscriptionPlansModel::SubtitleRole).toString(), QStringLiteral("Annual subscription"));
        QCOMPARE(m_model.data(index, ApiSubscriptionPlansModel::RecommendedRole).toBool(), true);
        QCOMPARE(m_model.data(index, ApiSubscriptionPlansModel::CheckoutUrlRole).toString(), QStringLiteral("https://example.com/yearly"));
        QCOMPARE(m_model.data(index, ApiSubscriptionPlansModel::IsTrialRole).toBool(), false);
        QCOMPARE(m_model.data(index, ApiSubscriptionPlansModel::StoreProductIdRole).toString(), QStringLiteral("yearly_product"));
        QCOMPARE(m_model.data(index, ApiSubscriptionPlansModel::HasFreeTrialRole).toBool(), true);
        QCOMPARE(m_model.data(index, ApiSubscriptionPlansModel::TrialDaysRole).toInt(), 7);
    }

    void invalidIndexesReturnInvalidData()
    {
        m_model.updateModel(createPlans());

        QVERIFY(!m_model.data(QModelIndex(), ApiSubscriptionPlansModel::BillingPeriodRole).isValid());

        QVERIFY(!m_model.data(m_model.index(-1, 0), ApiSubscriptionPlansModel::BillingPeriodRole).isValid());
        QVERIFY(!m_model.data(m_model.index(3, 0), ApiSubscriptionPlansModel::BillingPeriodRole).isValid());
        QVERIFY(!m_model.data(m_model.index(0, 0), Qt::DisplayRole).isValid());
    }

    void unknownRoleReturnsInvalidData()
    {
        m_model.updateModel(createPlans());

        QVERIFY(!m_model.data(m_model.index(0, 0), Qt::UserRole + 1000).isValid());
    }

    void updateModelIgnoresNonObjectValues()
    {
        QJsonArray plans;
        plans.append(createPlans().at(0));
        plans.append(QJsonValue(QStringLiteral("invalid")));
        plans.append(QJsonValue(42));
        plans.append(QJsonValue(QJsonArray { }));
        plans.append(createPlans().at(1));

        m_model.updateModel(plans);

        QCOMPARE(m_model.rowCount(), 2);

        QCOMPARE(m_model.data(m_model.index(0, 0), ApiSubscriptionPlansModel::StoreProductIdRole).toString(), QStringLiteral("monthly_product"));
        QCOMPARE(m_model.data(m_model.index(1, 0), ApiSubscriptionPlansModel::StoreProductIdRole).toString(), QStringLiteral("yearly_product"));
    }

    void missingFieldsUseDefaultValues()
    {
        m_model.updateModel({ QJsonObject { } });

        QCOMPARE(m_model.rowCount(), 1);

        const QModelIndex index = m_model.index(0, 0);

        QCOMPARE(m_model.data(index, ApiSubscriptionPlansModel::BillingPeriodRole).toString(), QString());
        QCOMPARE(m_model.data(index, ApiSubscriptionPlansModel::PriceAmountRole).toDouble(), 0.0);
        QVERIFY(!m_model.data(index, ApiSubscriptionPlansModel::RecommendedRole).toBool());
        QVERIFY(!m_model.data(index, ApiSubscriptionPlansModel::HasFreeTrialRole).toBool());
        QCOMPARE(m_model.data(index, ApiSubscriptionPlansModel::TrialDaysRole).toInt(), 0);
    }

    void planAtReturnsCorrectValues()
    {
        m_model.updateModel(createPlans());

        const QVariantMap plan = m_model.planAt(1);

        QCOMPARE(plan.value("billingPeriod").toString(), QStringLiteral("1 year"));
        QCOMPARE(plan.value("priceLabel").toString(), QStringLiteral("$36.00"));
        QCOMPARE(plan.value("priceAmount").toDouble(), 36.0);
        QVERIFY(plan.value("recommended").toBool());
        QVERIFY(plan.value("hasFreeTrial").toBool());
        QCOMPARE(plan.value("trialDays").toInt(), 7);
    }

    void planAtReturnsEmptyMapForInvalidIndex()
    {
        m_model.updateModel(createPlans());

        QVERIFY(m_model.planAt(-1).isEmpty());
        QVERIFY(m_model.planAt(3).isEmpty());
    }

    void recommendedRowIndexReturnsFirstRecommendedPlan()
    {
        m_model.updateModel(createPlans());

        QCOMPARE(m_model.recommendedRowIndex(), 1);
    }

    void recommendedRowIndexReturnsZeroWhenNoPlanIsRecommended()
    {
        const QJsonArray plans = { createPlan("1 month", "$5.00", 5.0, "", false, "", false, "monthly", false, 0),
                                   createPlan("1 year", "$36.00", 36.0, "", false, "", false, "yearly", false, 0) };

        m_model.updateModel(plans);

        QCOMPARE(m_model.recommendedRowIndex(), 0);
    }

    void hasAnyFreeTrial()
    {
        m_model.updateModel(createPlans());

        QVERIFY(m_model.hasAnyFreeTrial());
    }

    void hasAnyFreeTrialReturnsFalseWhenNoPlanHasFreeTrial()
    {
        const QJsonArray plans = { createPlan("1 month", "$5.00", 5.0, "", false, "", false, "monthly", false, 0) };

        m_model.updateModel(plans);

        QVERIFY(!m_model.hasAnyFreeTrial());
    }

    void rowForStoreProductId()
    {
        m_model.updateModel(createPlans());

        QCOMPARE(m_model.rowForStoreProductId("monthly_product"), 0);
        QCOMPARE(m_model.rowForStoreProductId("yearly_product"), 1);
        QCOMPARE(m_model.rowForStoreProductId("trial_product"), 2);
    }

    void rowForUnknownStoreProductIdReturnsMinusOne()
    {
        m_model.updateModel(createPlans());

        QCOMPARE(m_model.rowForStoreProductId("unknown_product"), -1);
    }

    void clearRemovesAllPlans()
    {
        m_model.updateModel(createPlans());
        QCOMPARE(m_model.rowCount(), 3);

        QSignalSpy resetSpy(&m_model, &QAbstractItemModel::modelReset);
        QVERIFY(resetSpy.isValid());

        m_model.clear();

        QCOMPARE(m_model.rowCount(), 0);
        QCOMPARE(resetSpy.count(), 1);
        QVERIFY(m_model.planAt(0).isEmpty());
        QVERIFY(!m_model.hasAnyFreeTrial());
        QCOMPARE(m_model.rowForStoreProductId("yearly_product"), -1);
    }

    void updateModelReplacesPreviousData()
    {
        m_model.updateModel(createPlans());

        const QJsonArray newPlans = { createPlan("6 months", "$20.00", 20.0, "", true, "", false, "half_year", false, 0) };

        m_model.updateModel(newPlans);

        QCOMPARE(m_model.rowCount(), 1);
        QCOMPARE(m_model.data(m_model.index(0, 0), ApiSubscriptionPlansModel::BillingPeriodRole).toString(), QStringLiteral("6 months"));
    }

    void roleNames()
    {
        const auto roles = m_model.roleNames();

        QCOMPARE(roles.value(ApiSubscriptionPlansModel::BillingPeriodRole), QByteArray("billingPeriod"));
        QCOMPARE(roles.value(ApiSubscriptionPlansModel::PriceLabelRole), QByteArray("priceLabel"));
        QCOMPARE(roles.value(ApiSubscriptionPlansModel::PriceAmountRole), QByteArray("priceAmount"));
        QCOMPARE(roles.value(ApiSubscriptionPlansModel::SubtitleRole), QByteArray("subtitle"));
        QCOMPARE(roles.value(ApiSubscriptionPlansModel::RecommendedRole), QByteArray("recommended"));
        QCOMPARE(roles.value(ApiSubscriptionPlansModel::CheckoutUrlRole), QByteArray("checkoutUrl"));
        QCOMPARE(roles.value(ApiSubscriptionPlansModel::IsTrialRole), QByteArray("isTrial"));
        QCOMPARE(roles.value(ApiSubscriptionPlansModel::StoreProductIdRole), QByteArray("storeProductId"));
        QCOMPARE(roles.value(ApiSubscriptionPlansModel::HasFreeTrialRole), QByteArray("hasFreeTrial"));
        QCOMPARE(roles.value(ApiSubscriptionPlansModel::TrialDaysRole), QByteArray("trialDays"));
    }

    void modelConsistency()
    {
        QAbstractItemModelTester tester(&m_model, QAbstractItemModelTester::FailureReportingMode::QtTest);

        m_model.updateModel(createPlans());
        m_model.clear();
        m_model.updateModel(createPlans());
    }
};

QTEST_MAIN(TestApiSubscriptionPlansModel)
#include "testApiSubscriptionPlansModel.moc"
