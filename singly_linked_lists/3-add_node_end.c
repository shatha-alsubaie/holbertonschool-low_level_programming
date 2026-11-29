#include <stdlib.h>
#include "lists.h"

/**
 * make_node - creates a node holding a copy of str
 * @str: the string to copy into the node
 *
 * Return: the new node, or NULL on failure
 */
list_t *make_node(const char *str)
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
 * add_node_end - adds a new node at the end of a list_t list
 * @head: pointer to the pointer to the head of the list
 * @str: string to duplicate into the new node
 *
 * Return: the address of the new element, or NULL if it failed
 */
list_t *add_node_end(list_t **head, const char *str)
{
	list_t *node, *last;

	if (head == NULL || str == NULL)
		return (NULL);
	node = make_node(str);
	if (node == NULL)
		return (NULL);
	if (*head == NULL)
	{
		*head = node;
		return (node);
	}
	last = *head;
	while (last->next != NULL)
		last = last->next;
	last->next = node;
	return (node);
}
