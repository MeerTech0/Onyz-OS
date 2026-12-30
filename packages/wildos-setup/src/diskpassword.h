#pragma once

#include <QByteArray>
#include <functional>

/* The disk password that goes with an account's password, for people who
 * use one password for both (see "One password" in
 * docs/first-boot-contract.md).
 *
 * The new password gets a key slot of its own, tested, before the account
 * changes, and the old slot goes only after that. A journal without any
 * password in it says how far a change got, so one that was cut short is
 * finished or undone by resume(). At every point in between, a password
 * that opens the disk is one the person knows.
 *
 * Slots with a LUKS2 token (the recovery key once checked, the lockdown
 * password, a TPM PIN, a security key) are never tried and never removed,
 * and neither is a slot the password typed does not open.
 */
namespace DiskPassword
{
// The password opens the encrypted disk this system starts from, with a key
// slot that is nobody else's.
bool opensDisk(const QByteArray &password);

enum class Result {
    Changed, // both
    OldKeyLeft, // both, but the old password still opens the disk as well
    DiskRefused, // nothing changed: the disk could not take the new one
    AccountRefused, // nothing changed: changeAccount said no
};

// Changes the disk password from current to next around changeAccount, which
// changes the account's.
Result change(const QByteArray &user, const QByteArray &current, const QByteArray &next, const std::function<bool()> &changeAccount);

// After a power cut: finishes the change when the account has the new
// password, undoes it when it has the old one. Does nothing without a
// journal, or while a change is running.
void resume();
}
