#include <stdlib.h>
#include "lists.h"

/**
 * new_node - creates a node holding a copy of str
 * @str: the string to copy into the node
 *
 * Return: the new node, or NULL on failure
 */
list_t *new_node(const char *str)
{
	list_t *node;
	unsigned int len = 0, i;

	node = malloc(sizeof(list_t));
	if (node == NULL)
		return (NULL);
	while (str[len] != '\0')
		len++;
	node->str = malloc(len + 1);
	if (node->str == NULL)
	{
		free(node);
		return (NULL);
	}
	for (i = 0; i <= len; i++)
		node->str[i] = str[i];
	node->len = len;
	node->next = NULL;
	return (node);
}

/**
 * add_node - adds a new node at the beginning of a list_t list
 * @head: pointer to the pointer to the head of the list
 * @str: string to duplicate into the new node
 *
 * Return: the address of the new element, or NULL if it failed
 */
list_t *add_node(list_t **head, const char *str)
{
	list_t *node;

	if (head == NULL || str == NULL)
		return (NULL);
	node = new_node(str);
	if (node == NULL)
		return (NULL);
	node->next = *head;
	*head = node;
	return (node);
}
