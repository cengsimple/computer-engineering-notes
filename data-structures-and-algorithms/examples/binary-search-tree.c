#include <stdio.h>
#include <stdlib.h>

typedef struct BstNode {
    int key;
    struct BstNode *left;
    struct BstNode *right;
} BstNode;


static BstNode* createNode(int key){
    BstNode *node = malloc(sizeof(BstNode));
    if (!node) {
        return NULL;
    }   
    node->key = key;
    node->left = NULL;
    node->right = NULL;

    return node;
}

BstNode* bstInsert(BstNode *root, int key) {
    if (!root) {
        return createNode(key);
    }

    if(key < root->key) {
        root->left = bstInsert(root->left, key);
    } else if(key > root->key) {
        root->right = bstInsert(root->right, key);
    }

    return root;
}

const BstNode* bstSearch(const BstNode* root, int key){
    while (root) {
        if (key == root->key) {
            return root;
        }
        root = (key < root->key) ? root->left : root->right;
    }
    return NULL;
}

void bstPrintOrder(const BstNode* root) {
    if (!root) {
        return;
    }
    bstPrintOrder(root->left);
    printf("%d ", root->key);
    bstPrintOrder(root->right);
}

void bstFree(BstNode* root) {
    if (!root) {
        return;
    }
    bstFree(root->left);
    bstFree(root->right);
    free(root);
}

int main(void) {
    BstNode* root = NULL;
    
    int keys[] = {50,30,70,20,40,60,80};
    size_t n = sizeof(keys) / sizeof(keys[0]);
    
    for (size_t i = 0; i < n; i++)
    {
        root = bstInsert(root, keys[i]);
    }
    
    bstPrintOrder(root);
    printf("\n");

    const BstNode *found = bstSearch(root, 40);
    printf("Search 40: %s\n", found ? "found" : "missing");

    bstFree(root);
    return 0;
}