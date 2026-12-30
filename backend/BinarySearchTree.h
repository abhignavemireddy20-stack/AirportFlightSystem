#ifndef BINARY_SEARCH_TREE_H
#define BINARY_SEARCH_TREE_H

#include "Flight.h"
#include <vector>
#include <string>
#include <sstream>
#include <algorithm>
#include <cmath>

struct BSTSearchResult {
    bool found = false;
    Flight flight;
    std::vector<int> pathIds;
    int comparisons = 0;
};

/**
 * BinarySearchTree
 * Manual pointer-based Binary Search Tree keyed by unique Flight ID.
 */
class BinarySearchTree {
private:
    struct BSTNode {
        Flight data;
        BSTNode* left;
        BSTNode* right;

        explicit BSTNode(const Flight& f) : data(f), left(nullptr), right(nullptr) {}
    };

    BSTNode* root;
    int nodeCount;

    void destroyTree(BSTNode* node) {
        if (!node) return;
        destroyTree(node->left);
        destroyTree(node->right);
        delete node;
    }

    BSTNode* insertNode(BSTNode* node, const Flight& flight, bool& inserted) {
        if (!node) {
            inserted = true;
            ++nodeCount;
            return new BSTNode(flight);
        }
        if (flight.getId() < node->data.getId()) {
            node->left = insertNode(node->left, flight, inserted);
        } else if (flight.getId() > node->data.getId()) {
            node->right = insertNode(node->right, flight, inserted);
        } else {
            // Duplicate Flight ID not permitted
            inserted = false;
        }
        return node;
    }

    BSTNode* findMinNode(BSTNode* node) const {
        while (node && node->left) {
            node = node->left;
        }
        return node;
    }

    BSTNode* removeNode(BSTNode* node, int flightId, bool& removed, Flight* outFlight) {
        if (!node) return nullptr;
        if (flightId < node->data.getId()) {
            node->left = removeNode(node->left, flightId, removed, outFlight);
        } else if (flightId > node->data.getId()) {
            node->right = removeNode(node->right, flightId, removed, outFlight);
        } else {
            removed = true;
            if (outFlight && nodeCount > 0) {
                // Only capture target node data on the first match
                if (outFlight->getId() == 0) *outFlight = node->data;
            }
            // Case 1 & 2: Leaf or single child
            if (!node->left) {
                BSTNode* temp = node->right;
                delete node;
                --nodeCount;
                return temp;
            }
            if (!node->right) {
                BSTNode* temp = node->left;
                delete node;
                --nodeCount;
                return temp;
            }
            // Case 3: Two children -> replace with inorder successor
            BSTNode* successor = findMinNode(node->right);
            node->data = successor->data;
            bool dummy = false;
            node->right = removeNode(node->right, successor->data.getId(), dummy, nullptr);
        }
        return node;
    }

    void inorderHelper(BSTNode* node, std::vector<Flight>& out) const {
        if (!node) return;
        inorderHelper(node->left, out);
        out.push_back(node->data);
        inorderHelper(node->right, out);
    }

    void preorderHelper(BSTNode* node, std::vector<Flight>& out) const {
        if (!node) return;
        out.push_back(node->data);
        preorderHelper(node->left, out);
        preorderHelper(node->right, out);
    }

    void postorderHelper(BSTNode* node, std::vector<Flight>& out) const {
        if (!node) return;
        postorderHelper(node->left, out);
        postorderHelper(node->right, out);
        out.push_back(node->data);
    }

    int heightHelper(BSTNode* node) const {
        if (!node) return 0;
        return 1 + std::max(heightHelper(node->left), heightHelper(node->right));
    }

    bool isBalancedHelper(BSTNode* node) const {
        if (!node) return true;
        int lh = heightHelper(node->left);
        int rh = heightHelper(node->right);
        if (std::abs(lh - rh) > 1) return false;
        return isBalancedHelper(node->left) && isBalancedHelper(node->right);
    }

    void serializeTreeNode(BSTNode* node, std::ostringstream& oss) const {
        if (!node) {
            oss << "null";
            return;
        }
        oss << "{"
            << "\"id\":" << node->data.getId() << ","
            << "\"flight\":" << node->data.toJson() << ","
            << "\"left\":";
        serializeTreeNode(node->left, oss);
        oss << ",\"right\":";
        serializeTreeNode(node->right, oss);
        oss << "}";
    }

    static std::string flightVectorToJson(const std::vector<Flight>& list) {
        std::ostringstream oss;
        oss << "[";
        for (size_t i = 0; i < list.size(); ++i) {
            if (i > 0) oss << ",";
            oss << list[i].toJson();
        }
        oss << "]";
        return oss.str();
    }

public:
    BinarySearchTree() : root(nullptr), nodeCount(0) {}
    ~BinarySearchTree() { destroyTree(root); }

    // Disable accidental shallow copies
    BinarySearchTree(const BinarySearchTree&) = delete;
    BinarySearchTree& operator=(const BinarySearchTree&) = delete;

    void clear() {
        destroyTree(root);
        root = nullptr;
        nodeCount = 0;
    }

    int size() const { return nodeCount; }
    bool isEmpty() const { return root == nullptr; }
    int getHeight() const { return heightHelper(root); }
    bool isBalanced() const { return isBalancedHelper(root); }

    bool insert(const Flight& flight) {
        bool inserted = false;
        root = insertNode(root, flight, inserted);
        return inserted;
    }

    BSTSearchResult searchWithPath(int flightId) const {
        BSTSearchResult result;
        BSTNode* current = root;
        while (current) {
            result.pathIds.push_back(current->data.getId());
            ++result.comparisons;
            if (flightId == current->data.getId()) {
                result.found = true;
                result.flight = current->data;
                return result;
            } else if (flightId < current->data.getId()) {
                current = current->left;
            } else {
                current = current->right;
            }
        }
        return result;
    }

    bool search(int flightId, Flight& outFlight) const {
        BSTSearchResult res = searchWithPath(flightId);
        if (res.found) {
            outFlight = res.flight;
            return true;
        }
        return false;
    }

    bool contains(int flightId) const {
        Flight dummy;
        return search(flightId, dummy);
    }

    bool updateFlight(const Flight& updated) {
        BSTNode* current = root;
        while (current) {
            if (updated.getId() == current->data.getId()) {
                current->data = updated;
                return true;
            } else if (updated.getId() < current->data.getId()) {
                current = current->left;
            } else {
                current = current->right;
            }
        }
        return false;
    }

    bool remove(int flightId, Flight* removedOut = nullptr) {
        bool removed = false;
        Flight captured;
        root = removeNode(root, flightId, removed, &captured);
        if (removed && removedOut) {
            *removedOut = captured;
        }
        return removed;
    }

    std::vector<Flight> inorder() const {
        std::vector<Flight> out;
        inorderHelper(root, out);
        return out;
    }

    std::vector<Flight> preorder() const {
        std::vector<Flight> out;
        preorderHelper(root, out);
        return out;
    }

    std::vector<Flight> postorder() const {
        std::vector<Flight> out;
        postorderHelper(root, out);
        return out;
    }

    std::string toJson() const {
        std::ostringstream oss;
        oss << "{";
        oss << "\"nodeCount\":" << nodeCount << ",";
        oss << "\"height\":" << getHeight() << ",";
        oss << "\"isBalanced\":" << (isBalanced() ? "true" : "false") << ",";
        oss << "\"rootId\":" << (root ? root->data.getId() : 0) << ",";
        oss << "\"tree\":";
        serializeTreeNode(root, oss);
        oss << ",\"inorder\":" << flightVectorToJson(inorder());
        oss << ",\"preorder\":" << flightVectorToJson(preorder());
        oss << ",\"postorder\":" << flightVectorToJson(postorder());
        oss << "}";
        return oss.str();
    }
};

#endif // BINARY_SEARCH_TREE_H
