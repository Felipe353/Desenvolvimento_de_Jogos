#include "BehaviorTree.hpp"

#include <stdexcept>

namespace {
void requireNoNull(const std::vector<BTNodePtr>& children, const char* who) {
    for (const auto& c : children) {
        if (!c) throw std::invalid_argument(std::string(who) + ": filho nulo");
    }
}
} // namespace

// --- Selector ---------------------------------------------------------------
SelectorNode::SelectorNode(std::vector<BTNodePtr> children)
    : m_children(std::move(children)) {
    requireNoNull(m_children, "SelectorNode");
}

BTResult SelectorNode::tick(const BTContext& context) const {
    for (const auto& child : m_children) {
        BTResult r = child->tick(context);
        if (r.success) return r;          // primeiro sucesso vence
    }
    return {false, {}};                   // todos falharam (ou sem filhos)
}

// --- Sequence ---------------------------------------------------------------
SequenceNode::SequenceNode(std::vector<BTNodePtr> children)
    : m_children(std::move(children)) {
    requireNoNull(m_children, "SequenceNode");
}

BTResult SequenceNode::tick(const BTContext& context) const {
    BTResult result{true, {}};
    for (const auto& child : m_children) {
        BTResult r = child->tick(context);
        if (!r.success) return {false, {}};          // primeira falha aborta
        if (!r.command.empty()) result.command = std::move(r.command);
    }
    return result;                                   // vazio => sucesso sem comando
}

// --- Condition --------------------------------------------------------------
ConditionNode::ConditionNode(std::string name) : m_name(std::move(name)) {}

BTResult ConditionNode::tick(const BTContext& context) const {
    for (const auto& [key, value] : context) {
        if (key == m_name) return {value != 0, {}};  // primeira ocorrência
    }
    return {false, {}};                              // fato ausente => falso
}

// --- Action -----------------------------------------------------------------
ActionNode::ActionNode(std::string command) : m_command(std::move(command)) {}

BTResult ActionNode::tick(const BTContext&) const {
    return {true, m_command};
}

// --- BehaviorTree -----------------------------------------------------------
BehaviorTree::BehaviorTree(BTNodePtr root) : m_root(std::move(root)) {
    if (!m_root) throw std::invalid_argument("BehaviorTree: raiz nula");
}

std::string BehaviorTree::tick(const BTContext& context) const {
    BTResult r = m_root->tick(context);
    return r.success ? std::move(r.command) : std::string{};
}
