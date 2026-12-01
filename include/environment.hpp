#pragma once
#include <string>
#include <unordered_map>
#include <memory>
#include "value.hpp"

struct VarEntry {
    ValuePtr value;
    bool mutable_;
};

class Environment : public std::enable_shared_from_this<Environment> {
public:
    explicit Environment(std::shared_ptr<Environment> parent = nullptr)
        : parent_(std::move(parent)) {
    }

    void define(const std::string& name, ValuePtr val,
                bool mutable_ = true);
    ValuePtr get(const std::string& name, int line = -1) const;
    virtual void set(const std::string& name, ValuePtr val, int line = -1);
    virtual ValuePtr* getAddr(const std::string& name);
    // Assign inside THIS environment only; never walks to the parent. Returns
    // false when the name is not declared here. Used by MethodScope so a bare
    // field assignment inside a method writes the instance field instead of the
    // class-level default that a plain parent walk would reach first.
    bool setLocal(const std::string& name, ValuePtr val, int line = -1);

    bool has(const std::string& name) const;
    bool hasLocal(const std::string& name) const;

    std::shared_ptr<Environment> parent() const { return parent_; }

    std::unordered_map<std::string, VarEntry>& vars() { return vars_; }
    const std::unordered_map<std::string, VarEntry>& vars() const { return vars_; }

protected:
    // Lookup inside a single environment. Overridden by MethodScope so an
    // inherited method resolves instance fields before its declaring class.
    virtual bool lookupLocal(const std::string& name, ValuePtr& out) const;

private:
    std::shared_ptr<Environment> parent_;
    std::unordered_map<std::string, VarEntry> vars_;
};

// Environment chained as: instance members -> declaring class methods -> outer scope.
// Used when a method declared by a base class runs against a derived instance, so
// `this.field` reaches the object without the class-level field defaults shadowing it.
class MethodScope : public Environment {
public:
    MethodScope(std::shared_ptr<Environment> outer, std::shared_ptr<ClassInstance> inst)
        : Environment(std::move(outer)), instance_(std::move(inst)) {}

    // Mirror lookupLocal for writes: a bare assignment to an instance field
    // inside a method must update the instance, not the class-level default
    // that a plain parent walk would find first (that bug made `count = ...`
    // inside a method mutate the class, sharing state across instances).
    void set(const std::string& name, ValuePtr val, int line = -1) override {
        if (instance_ && instance_->members && instance_->members->hasLocal(name) &&
            instance_->members->setLocal(name, std::move(val), line)) {
            return;
        }
        Environment::set(name, std::move(val), line);
    }

    ValuePtr* getAddr(const std::string& name) override {
        if (instance_ && instance_->members && instance_->members->hasLocal(name))
            return instance_->members->getAddr(name);
        return Environment::getAddr(name);
    }

protected:
    bool lookupLocal(const std::string& name, ValuePtr& out) const override {
        if (instance_ && instance_->members && instance_->members->hasLocal(name)) {
            out = instance_->members->get(name);
            return true;
        }
        return Environment::lookupLocal(name, out);
    }

private:
    std::shared_ptr<ClassInstance> instance_;
};
